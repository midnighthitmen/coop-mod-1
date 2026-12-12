#include <windows.h>
#include <shlobj.h>
#include <string>
#include <vector>
#include <map>
#include <set>
#include <mutex>
#include <atomic>
#include <cstdio>
#include "sync.h"
#include "protocol.h"
#include "script.h"
#include "log.h"

static const char* kSyncName = "CoopSync";   // the host's join/catch-up save (overwritten each time)

std::wstring SaveFolder() {
    static std::wstring cached;
    if (!cached.empty()) return cached;
    PWSTR docs = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Documents, 0, nullptr, &docs)) && docs) {
        cached = std::wstring(docs) + L"\\BioshockHD\\BioShock\\SaveGames\\";
        CoTaskMemFree(docs);
    }
    return cached;
}

static std::wstring Widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

static bool ReadWhole(const std::wstring& path, std::vector<unsigned char>& out) {
    HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER sz{}; GetFileSizeEx(f, &sz);
    bool ok = sz.QuadPart > 0 && sz.QuadPart <= kMaxSaveSize;
    if (ok) {
        out.resize((size_t)sz.QuadPart);
        DWORD got = 0;
        ok = ReadFile(f, out.data(), (DWORD)out.size(), &got, nullptr) && got == out.size();
    }
    CloseHandle(f);
    return ok;
}

static bool LooksLikeSave(const std::vector<unsigned char>& d) { return d.size() > 64 && memcmp(d.data(), "RGMH", 4) == 0; }

static ULONGLONG FileStamp(const std::wstring& path, ULONGLONG* size = nullptr) {
    WIN32_FILE_ATTRIBUTE_DATA a{};
    if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &a)) return 0;
    if (size) *size = ((ULONGLONG)a.nFileSizeHigh << 32) | a.nFileSizeLow;
    return ((ULONGLONG)a.ftLastWriteTime.dwHighDateTime << 32) | a.ftLastWriteTime.dwLowDateTime;
}

// Before a received save replaces one of this player's own files, keep a copy in coop\save_backups.
static void BackupIfExists(const std::wstring& path, const std::string& name) {
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) return;
    std::wstring dir = std::wstring(ModFolder()) + L"save_backups\\";
    CreateDirectoryW(dir.c_str(), nullptr);
    SYSTEMTIME t; GetLocalTime(&t);
    wchar_t stamp[40]; swprintf_s(stamp, L"%04d%02d%02d_%02d%02d%02d_", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    std::wstring dst = dir + stamp + Widen(name);
    if (CopyFileW(path.c_str(), dst.c_str(), TRUE)) Log("Sync: kept a copy of my own %s in coop\\save_backups", name.c_str());
}

static std::mutex s_mx;
static std::string s_status;
static void SetStatus(const std::string& st) { std::lock_guard<std::mutex> l(s_mx); s_status = st; }
const char* SyncStatus() {
    static std::string copy;
    std::lock_guard<std::mutex> l(s_mx);
    copy = s_status;
    return copy.c_str();
}

// ---------------- host side ----------------
static std::set<uint64_t> s_waiting;            // clients that asked for the game
static DWORD s_lastSaveTry = 0;
static std::atomic<int> s_saveState{ 0 };       // 0 idle, 1 saving on the game thread, 2 done
static ULONGLONG s_stampBefore = 0;
static uint32_t s_xferId = 0;
static std::map<std::string, ULONGLONG> s_knownSaves;   // shared-save watcher: name -> stamp already sent
static std::map<std::string, ULONGLONG> s_pendingStable; // name -> stamp seen last poll (wait until unchanged)
static DWORD s_lastScan = 0;
static bool s_scannedOnce = false;
static size_t s_lastClientCount = 0;

void SyncOnRequest(uint64_t from) {
    std::lock_guard<std::mutex> l(s_mx);
    if (s_waiting.insert(from).second) Log("Sync: a player asked for the game; saving it for them");
}

static void SendFile(uint64_t to, SyncSendFn send, const std::string& name, const std::vector<unsigned char>& data, uint8_t kind) {
    PktFileBegin b{};
    b.h = { kMagic, kProto, PKT_FILE_BEGIN };
    b.xfer = ++s_xferId; b.kind = kind;
    strncpy(b.name, name.c_str(), sizeof(b.name) - 1);
    b.size = (uint32_t)data.size(); b.crc = Crc32(data.data(), data.size());
    send(to, &b, sizeof(b));
    std::vector<unsigned char> pk(sizeof(PktFileChunkHdr) + kChunk);
    for (uint32_t off = 0; off < data.size(); off += kChunk) {
        uint16_t len = (uint16_t)((data.size() - off) < kChunk ? (data.size() - off) : kChunk);
        PktFileChunkHdr c{ { kMagic, kProto, PKT_FILE_CHUNK }, b.xfer, off, len };
        memcpy(pk.data(), &c, sizeof(c));
        memcpy(pk.data() + sizeof(c), data.data() + off, len);
        send(to, pk.data(), (uint32_t)(sizeof(c) + len));
    }
}

static void HostTick(const std::vector<uint64_t>& clients, SyncSendFn send) {
    DWORD now = GetTickCount();
    std::wstring folder = SaveFolder();
    if (folder.empty()) return;
    std::wstring syncPath = folder + Widen(kSyncName) + L".bsb";

    // --- join / catch-up: save CoopSync on the game thread, then send it ---
    bool anyWaiting;
    { std::lock_guard<std::mutex> l(s_mx); for (auto it = s_waiting.begin(); it != s_waiting.end();) {
        bool known = false; for (auto c : clients) known |= c == *it;
        it = known ? std::next(it) : s_waiting.erase(it); }
      anyWaiting = !s_waiting.empty(); }
    if (anyWaiting && s_saveState == 0 && now - s_lastSaveTry > 4000) {
        s_lastSaveTry = now;
        s_stampBefore = FileStamp(syncPath);
        s_saveState = 1;
        SetStatus("Saving the game for a joining player...");
        RunOnGameThread([] {
            ConsoleCommand(L"SAVEGAMESCRIPTED " + Widen(kSyncName));   // refused by the game during cutscenes etc.
            s_saveState = 2;
        });
    }
    if (s_saveState == 2) {
        s_saveState = 0;
        std::vector<unsigned char> data;
        if (FileStamp(syncPath) != s_stampBefore && ReadWhole(syncPath, data) && LooksLikeSave(data)) {
            std::set<uint64_t> to;
            { std::lock_guard<std::mutex> l(s_mx); to.swap(s_waiting); }
            for (uint64_t c : to) SendFile(c, send, std::string(kSyncName) + ".bsb", data, FILE_SYNC_LOAD);
            Log("Sync: sent the game (%u KB) to %d player(s)", (unsigned)(data.size() / 1024), (int)to.size());
            SetStatus("");
            s_knownSaves[std::string(kSyncName) + ".bsb"] = FileStamp(syncPath);
        } else {
            SetStatus("Waiting until the game can be saved (cutscene?) for a joining player...");
        }
    }

    // --- shared saves: send every new or changed save to everyone ---
    if (now - s_lastScan < 2000) return;
    s_lastScan = now;
    bool newClient = clients.size() > s_lastClientCount;
    s_lastClientCount = clients.size();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((folder + L"*.bsb").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        std::string name; for (wchar_t* p = fd.cFileName; *p; ++p) name += (*p < 128) ? (char)*p : '?';
        if (!SaveNameSafe(name.c_str()) || _stricmp(name.c_str(), "CoopSync.bsb") == 0) continue;
        ULONGLONG stamp = ((ULONGLONG)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime;
        if (!s_scannedOnce) { s_knownSaves[name] = stamp; continue; }   // existing saves: not re-sent at start
        if (s_knownSaves[name] == stamp) continue;
        if (s_pendingStable[name] != stamp) { s_pendingStable[name] = stamp; continue; }   // still being written?
        std::vector<unsigned char> data;
        if (ReadWhole(folder + fd.cFileName, data) && LooksLikeSave(data)) {
            for (uint64_t c : clients) SendFile(c, send, name, data, FILE_SHARED);
            if (!clients.empty()) Log("Sync: shared save %s (%u KB) with %d player(s)", name.c_str(), (unsigned)(data.size() / 1024), (int)clients.size());
        }
        s_knownSaves[name] = stamp;
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    s_scannedOnce = true;
    (void)newClient;
}

// ---------------- client side ----------------
struct Incoming { uint32_t xfer = 0; uint8_t kind = 0; std::string name; uint32_t size = 0, crc = 0, got = 0; std::vector<unsigned char> data; };
static Incoming s_in;

void SyncOnPacket(uint64_t /*from: always the host, checked by the caller*/, const void* buf, uint32_t size) {
    const PktHeader* h = (const PktHeader*)buf;
    if (h->type == PKT_FILE_BEGIN && size == sizeof(PktFileBegin)) {
        PktFileBegin b; memcpy(&b, buf, sizeof(b)); b.name[sizeof(b.name) - 1] = 0;
        if (!SaveNameSafe(b.name) || b.size == 0 || b.size > kMaxSaveSize || (b.kind != FILE_SYNC_LOAD && b.kind != FILE_SHARED)) {
            Log("Sync: refused a file from the host (bad name or size)"); s_in = Incoming(); return;
        }
        s_in = Incoming();
        s_in.xfer = b.xfer; s_in.kind = b.kind; s_in.name = b.name; s_in.size = b.size; s_in.crc = b.crc;
        s_in.data.assign(b.size, 0);
        if (b.kind == FILE_SYNC_LOAD) SetStatus("Receiving the host's game...");
        return;
    }
    if (h->type != PKT_FILE_CHUNK || size < sizeof(PktFileChunkHdr) || !s_in.xfer) return;
    PktFileChunkHdr c; memcpy(&c, buf, sizeof(c));
    if (c.xfer != s_in.xfer || c.len != size - sizeof(c) || c.offset != s_in.got || (uint64_t)c.offset + c.len > s_in.size) {
        Log("Sync: file transfer out of order - dropped"); s_in = Incoming(); return;
    }
    memcpy(s_in.data.data() + c.offset, (const unsigned char*)buf + sizeof(c), c.len);
    s_in.got += c.len;
    if (s_in.got < s_in.size) return;

    // complete
    Incoming in = std::move(s_in); s_in = Incoming();
    if (Crc32(in.data.data(), in.data.size()) != in.crc || !LooksLikeSave(in.data)) { Log("Sync: received save is damaged - dropped"); return; }
    std::wstring folder = SaveFolder();
    if (folder.empty()) return;
    std::wstring path = folder + Widen(in.name);
    if (in.kind == FILE_SHARED) BackupIfExists(path, in.name);
    HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { Log("Sync: couldn't write %s", in.name.c_str()); return; }
    DWORD wrote = 0; WriteFile(f, in.data.data(), (DWORD)in.data.size(), &wrote, nullptr); CloseHandle(f);
    Log("Sync: received save %s (%u KB)", in.name.c_str(), (unsigned)(in.data.size() / 1024));
    if (in.kind == FILE_SYNC_LOAD) {
        SetStatus("Loading the host's game...");
        RunOnGameThread([] {
            Log("Sync: loading the host's game");
            ConsoleCommand(L"LOADGAME " + Widen(kSyncName));
            SetStatus("");
        });
    }
}

void SyncTick(bool isHost, const std::vector<uint64_t>& clients, SyncSendFn send) {
    if (isHost) HostTick(clients, send);
}

void SyncReset() {
    std::lock_guard<std::mutex> l(s_mx);
    s_waiting.clear();
    s_status.clear();
    s_in = Incoming();
    s_scannedOnce = false;
    s_knownSaves.clear(); s_pendingStable.clear();
}

// Dev: the whole join path on one PC - save "CoopSync" like a host, send it through the real packet code to
// ourselves like a client, which writes it and loads it.
void SyncDevLoopback() {
    std::atomic<bool> done{ false };
    RunOnGameThread([&done] { ConsoleCommand(L"SAVEGAMESCRIPTED " + Widen(kSyncName)); done = true; });
    for (int i = 0; i < 300 && !done; ++i) Sleep(100);
    std::vector<unsigned char> data;
    if (!done || !ReadWhole(SaveFolder() + Widen(kSyncName) + L".bsb", data) || !LooksLikeSave(data)) { Log("Sync: loopback test - no save made"); return; }
    Log("Sync: loopback test - sending %u KB to myself", (unsigned)(data.size() / 1024));
    SendFile(0, [](uint64_t, const void* d, uint32_t n) { SyncOnPacket(0, d, n); }, std::string(kSyncName) + ".bsb", data, FILE_SYNC_LOAD);
}
