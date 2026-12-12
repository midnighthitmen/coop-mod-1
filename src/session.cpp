#include <windows.h>
#include <mutex>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cstdarg>
#include "session.h"
#include "steam.h"
#include "log.h"
#include "version.h"

// ---------- Steam callback structs (Steam headers use 8-byte packing on Windows) ----------
#pragma pack(push, 8)
struct LobbyCreated_t { int32_t result; uint64_t lobby; };                                   // id 513
struct LobbyEnter_t { uint64_t lobby; uint32_t perms; bool locked; uint32_t response; };      // id 504
struct GameLobbyJoinRequested_t { uint64_t lobby; uint64_t friendId; };                       // id 333
struct P2PSessionRequest_t { uint64_t remote; };                                              // id 1202
#pragma pack(pop)
static_assert(sizeof(LobbyCreated_t) == 16, "LobbyCreated_t size");
static_assert(sizeof(LobbyEnter_t) == 24, "LobbyEnter_t size");

// Same declaration as Steam's CCallbackBase, so MSVC gives it the same layout Steam expects.
class CCallbackBase {
public:
    CCallbackBase() : m_nCallbackFlags(0), m_iCallback(0) {}
    virtual void Run(void* pvParam) = 0;
    virtual void Run(void* pvParam, bool bIOFailure, SteamAPICall_t hSteamAPICall) = 0;
    int GetICallback() { return m_iCallback; }
    virtual int GetCallbackSizeBytes() = 0;
protected:
    uint8_t m_nCallbackFlags;
    int m_iCallback;
};

template <class T, int ID> class Callback : public CCallbackBase {
public:
    using Fn = void (*)(const T&);
    explicit Callback(Fn fn) : m_fn(fn) {}
    void Register(SteamApi* s) { s->RegisterCallback(this, ID); }
    void Run(void* p) override { m_fn(*(const T*)p); }
    void Run(void* p, bool, SteamAPICall_t) override { m_fn(*(const T*)p); }
    int GetCallbackSizeBytes() override { return (int)sizeof(T); }
private:
    Fn m_fn;
};

// ---------- packets ----------
enum : uint8_t { PKT_PING = 1, PKT_PONG = 2 };
#pragma pack(push, 1)
struct PktHeader { uint32_t magic; uint8_t proto; uint8_t type; };
struct PktPing { PktHeader h; uint32_t seq; uint32_t sentMs; };
#pragma pack(pop)
constexpr uint32_t kMagic = 0x4F435342; // "BSCO"
constexpr uint8_t kProto = 1;

// ---------- state ----------
static std::mutex s_mx;                 // Steam callbacks run on the game's thread; the overlay runs per frame
static SessionState s_state = SessionState::Offline;
static char s_status[256] = "Not in a co-op session";
static uint64_t s_lobby = 0, s_self = 0;
static SteamAPICall_t s_pendingCall = 0;
static uint64_t s_pendingJoin = 0;      // lobby to join (from an invite)
static std::vector<uint64_t> s_p2pRequests;
static std::vector<PlayerInfo> s_players;
static DWORD s_lastPing = 0, s_lastRefresh = 0;
static uint32_t s_seq = 0;
static bool s_callbacksRegistered = false;

static void SetStatus(SessionState st, const char* fmt, ...) {
    s_state = st;
    va_list a; va_start(a, fmt); vsnprintf(s_status, sizeof(s_status), fmt, a); va_end(a);
    Log("Session: %s", s_status);
}

static void OnJoinRequested(const GameLobbyJoinRequested_t& e) {
    std::lock_guard<std::mutex> l(s_mx);
    s_pendingJoin = e.lobby;
}
static void OnP2PRequest(const P2PSessionRequest_t& e) {
    std::lock_guard<std::mutex> l(s_mx);
    s_p2pRequests.push_back(e.remote);
}
static Callback<GameLobbyJoinRequested_t, 333> s_cbJoin(OnJoinRequested);
static Callback<P2PSessionRequest_t, 1202> s_cbP2P(OnP2PRequest);

void SessionInit() {
    // Steam starts the game with "+connect_lobby <id>" when a friend accepts an invite while the game was closed.
    const wchar_t* cmd = GetCommandLineW();
    const wchar_t* p = wcsstr(cmd, L"+connect_lobby");
    if (p) {
        uint64_t id = _wcstoui64(p + wcslen(L"+connect_lobby"), nullptr, 10);
        if (id) { s_pendingJoin = id; Log("Session: started from a Steam invite"); }
    }
}

static PlayerInfo* FindPlayer(uint64_t id) {
    for (auto& p : s_players) if (p.steamId == id) return &p;
    return nullptr;
}

static void RefreshMembers(SteamApi* s) {
    uint64_t owner = s->GetLobbyOwner(s->mm, s_lobby);
    int n = s->GetNumLobbyMembers(s->mm, s_lobby);
    std::vector<PlayerInfo> now;
    for (int i = 0; i < n && i < kMaxPlayers; ++i) {
        uint64_t id = s->GetLobbyMemberByIndex(s->mm, s_lobby, i);
        PlayerInfo pi;
        if (PlayerInfo* old = FindPlayer(id)) pi = *old;
        pi.steamId = id;
        const char* nm = s->GetFriendPersonaName(s->friends, id);
        pi.name = nm ? nm : "?";
        pi.isHost = (id == owner);
        pi.isLocal = (id == s_self);
        if (!pi.isLocal && !FindPlayer(id)) {
            s->AcceptP2PSessionWithUser(s->net, id);
            Log("Session: player joined the lobby");
        }
        now.push_back(pi);
    }
    for (auto& old : s_players)
        if (!old.isLocal) {
            bool still = false;
            for (auto& p : now) still |= (p.steamId == old.steamId);
            if (!still) { s->CloseP2PSessionWithUser(s->net, old.steamId); Log("Session: player left the lobby"); }
        }
    s_players = now;
}

static void EnteredLobby(SteamApi* s, uint64_t lobby, bool asHost) {
    s_lobby = lobby;
    s_players.clear();
    if (asHost) {
        s->SetLobbyData(s->mm, lobby, "coop_ver", COOP_VERSION);
        s->SetLobbyData(s->mm, lobby, "game", "bioshock_remastered_coop");
    } else {
        const char* v = s->GetLobbyData(s->mm, lobby, "coop_ver");
        if (!v || strcmp(v, COOP_VERSION) != 0) {
            s->LeaveLobby(s->mm, lobby);
            s_lobby = 0;
            SetStatus(SessionState::Failed, "Can't join: the host has co-op mod version %s, you have %s. Both players need the same version.",
                      (v && *v) ? v : "(unknown)", COOP_VERSION);
            return;
        }
    }
    char connect[64];
    snprintf(connect, sizeof(connect), "+connect_lobby %llu", (unsigned long long)lobby);
    s->SetRichPresence(s->friends, "connect", connect);   // lets friends use "Join Game" in Steam
    RefreshMembers(s);
    SetStatus(SessionState::InLobby, asHost ? "Hosting a co-op session" : "In a co-op session");
}

static void PollCallResult(SteamApi* s) {
    if (!s_pendingCall) return;
    bool failed = false;
    if (!s->IsAPICallCompleted(s->utils, s_pendingCall, &failed)) return;
    SteamAPICall_t call = s_pendingCall;
    s_pendingCall = 0;
    if (s_state == SessionState::Creating) {
        LobbyCreated_t r{};
        if (!s->GetAPICallResult(s->utils, call, &r, sizeof(r), 513, &failed) || failed || r.result != 1) {
            SetStatus(SessionState::Failed, "Steam couldn't create the lobby (code %d). Check you're online in Steam.", r.result);
            return;
        }
        EnteredLobby(s, r.lobby, true);
    } else if (s_state == SessionState::Joining) {
        LobbyEnter_t r{};
        if (!s->GetAPICallResult(s->utils, call, &r, sizeof(r), 504, &failed) || failed || r.response != 1) {
            SetStatus(SessionState::Failed, "Couldn't join the session (it may be full or closed). Code %u.", r.response);
            return;
        }
        EnteredLobby(s, r.lobby, false);
    }
}

static void SendTo(SteamApi* s, uint64_t id, const void* data, uint32_t size) {
    s->SendP2PPacket(s->net, id, data, size, 0 /* unreliable */, 0);
}

static void ReadPackets(SteamApi* s) {
    uint32_t size = 0;
    uint8_t buf[1200];
    while (s->IsP2PPacketAvailable(s->net, &size, 0)) {
        uint64_t from = 0;
        if (!s->ReadP2PPacket(s->net, buf, sizeof(buf), &size, &from, 0)) break;
        PlayerInfo* p = FindPlayer(from);
        if (!p || p->isLocal) continue;                                  // only accept packets from lobby members
        if (size < sizeof(PktHeader)) continue;
        PktHeader* h = (PktHeader*)buf;
        if (h->magic != kMagic) continue;
        if (h->proto != kProto) { p->versionOk = false; continue; }
        if ((h->type == PKT_PING || h->type == PKT_PONG) && size == sizeof(PktPing)) {
            PktPing* pk = (PktPing*)buf;
            if (h->type == PKT_PING) { pk->h.type = PKT_PONG; SendTo(s, from, pk, sizeof(*pk)); }
            else {
                int rtt = (int)(GetTickCount() - pk->sentMs);
                if (rtt >= 0 && rtt < 10000) p->pingMs = (p->pingMs < 0) ? rtt : (p->pingMs * 3 + rtt) / 4;
            }
        }
    }
}

void SessionTick() {
    SteamApi* s = Steam();
    if (!s) return;
    if (!s_self) s_self = s->GetSteamID(s->user);
    if (!s_callbacksRegistered) {
        s_cbJoin.Register(s);
        s_cbP2P.Register(s);
        s_callbacksRegistered = true;
    }
    uint64_t join = 0;
    std::vector<uint64_t> reqs;
    {
        std::lock_guard<std::mutex> l(s_mx);
        join = s_pendingJoin; s_pendingJoin = 0;
        reqs.swap(s_p2pRequests);
    }
    if (join) {
        if (s_lobby) SessionLeave();
        s_pendingCall = s->JoinLobby(s->mm, join);
        SetStatus(SessionState::Joining, "Joining a friend's session...");
    }
    PollCallResult(s);
    if (s_state != SessionState::InLobby) return;

    for (uint64_t id : reqs) if (FindPlayer(id)) s->AcceptP2PSessionWithUser(s->net, id);
    DWORD now = GetTickCount();
    if (now - s_lastRefresh > 1000) { s_lastRefresh = now; RefreshMembers(s); }
    ReadPackets(s);
    if (now - s_lastPing > 500) {
        s_lastPing = now;
        PktPing pk{ { kMagic, kProto, PKT_PING }, ++s_seq, now };
        for (auto& p : s_players) if (!p.isLocal) SendTo(s, p.steamId, &pk, sizeof(pk));
    }
}

void SessionHost() {
    SteamApi* s = Steam();
    if (!s || s_state == SessionState::Creating || s_state == SessionState::Joining) return;
    if (s_lobby) SessionLeave();
    s_pendingCall = s->CreateLobby(s->mm, 1 /* friends only */, kMaxPlayers);
    SetStatus(SessionState::Creating, "Creating a co-op session...");
}

void SessionInviteFriends() {
    SteamApi* s = Steam();
    if (s && s_lobby) s->ActivateGameOverlayInviteDialog(s->friends, s_lobby);
}

void SessionLeave() {
    SteamApi* s = Steam();
    if (s && s_lobby) {
        for (auto& p : s_players) if (!p.isLocal) s->CloseP2PSessionWithUser(s->net, p.steamId);
        s->LeaveLobby(s->mm, s_lobby);
        s->ClearRichPresence(s->friends);
    }
    s_lobby = 0;
    s_pendingCall = 0;
    s_players.clear();
    SetStatus(SessionState::Offline, "Not in a co-op session");
}

SessionState SessionGetState() { return s_state; }
const char* SessionStatusText() { return s_status; }
std::vector<PlayerInfo> SessionPlayers() { return s_players; }
