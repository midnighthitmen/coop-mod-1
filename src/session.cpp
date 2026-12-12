#include <windows.h>
#include <mutex>
#include <atomic>
#include <deque>
#include <map>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cstdarg>
#include "session.h"
#include "steam.h"
#include "log.h"
#include "version.h"
#include "protocol.h"
#include "sync.h"

// ---------- Steam callback structs (Steam headers use 8-byte packing on Windows) ----------
#pragma pack(push, 8)
struct LobbyCreated_t { int32_t result; uint64_t lobby; };                                   // id 513
struct LobbyEnter_t { uint64_t lobby; uint32_t perms; bool locked; uint32_t response; };      // id 504
struct LobbyMatchList_t { uint32_t count; };                                                  // id 510
struct GameLobbyJoinRequested_t { uint64_t lobby; uint64_t friendId; };                       // id 333
struct P2PSessionRequest_t { uint64_t remote; };                                              // id 1202
struct FriendGameInfo_t { uint64_t gameId; uint32_t ip; uint16_t port; uint16_t queryPort; uint64_t lobby; };
#pragma pack(pop)
static_assert(sizeof(LobbyCreated_t) == 16, "LobbyCreated_t size");
static_assert(sizeof(LobbyEnter_t) == 24, "LobbyEnter_t size");
static_assert(sizeof(FriendGameInfo_t) == 24, "FriendGameInfo_t size");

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
enum : uint8_t { REJECT_VERSION = 1, REJECT_PASSWORD = 2, REJECT_FULL = 3 };
#pragma pack(push, 1)
struct PktPing { PktHeader h; uint32_t seq; uint32_t sentMs; };
struct PktHello { PktHeader h; char version[16]; uint64_t passwordHash; };
struct PktReject { PktHeader h; uint8_t reason; };
#pragma pack(pop)
constexpr int kSendUnreliable = 0, kSendReliable = 2;
static const char* kGameTag = "bioshock_remastered_coop";
constexpr uint64_t kBioShockAppId = 409710;

// ---------- state ----------
static std::mutex s_mx;                 // Steam callbacks run on the game's thread; the overlay runs per frame
static SessionState s_state = SessionState::Offline;
static char s_status[256] = "Not in a co-op session";
static uint64_t s_lobby = 0, s_self = 0;
static SteamAPICall_t s_pendingCall = 0, s_listCall = 0;
static uint64_t s_pendingJoin = 0;      // lobby to join (from an invite)
static std::vector<uint64_t> s_p2pRequests;
static std::vector<PlayerInfo> s_players;
static DWORD s_lastPing = 0, s_lastRefresh = 0, s_lastHello = 0, s_handshakeStart = 0;
static uint32_t s_seq = 0;
static bool s_callbacksRegistered = false;
static bool s_isHost = false;
static LobbySettings s_settings;
static std::string s_joinPassword;
static bool s_waitingForPassword = false;
static std::vector<LobbyListing> s_list;
static std::vector<uint64_t> s_friendLobbies;
// game-thread <-> session data (the game thread and the overlay thread both touch these)
static std::mutex s_gmx;
static PlayerState s_localState;
static bool s_haveLocal = false;
static std::vector<RemotePlayer> s_remotes;
static std::vector<GatherMsg> s_gathersIn;
static std::vector<TravelMsg> s_travelsIn;
static std::vector<ScriptMsg> s_scriptsIn;
static std::vector<ItemMsg> s_itemsIn;
static std::atomic<int> s_localSlot{ 0 };
static std::map<uint64_t, int> s_slots;   // every player's slot (0 = host, then lobby order)
static std::atomic<bool> s_active{ false };
struct Outgoing { bool toHostOnly; std::vector<unsigned char> bytes; bool unreliable = false; };
static std::deque<std::vector<unsigned char>> s_enemyIn;   // enemy packets for the game thread (checked again there)
static std::vector<Outgoing> s_outQueue;   // game thread -> sent by SessionTick (which owns the player list)
static DWORD s_lastStateSend = 0;
static bool s_regather = false;

static void StoreRemote(uint64_t id, const std::string& name, const PlayerState& st, bool isHost) {
    std::lock_guard<std::mutex> l(s_gmx);
    for (auto& r : s_remotes) if (r.steamId == id) {
        if (st.seq <= r.state.seq && r.state.seq - st.seq < 100000) return;   // old/duplicate packet
        r.state = st; r.name = name; r.recvMs = GetTickCount(); r.isHost = isHost; return;
    }
    RemotePlayer r; r.steamId = id; r.name = name; r.state = st; r.recvMs = GetTickCount(); r.isHost = isHost;
    s_remotes.push_back(r);
}

static void SetStatus(SessionState st, const char* fmt, ...) {
    s_state = st;
    va_list a; va_start(a, fmt); vsnprintf(s_status, sizeof(s_status), fmt, a); va_end(a);
    Log("Session: %s", s_status);
}

// Not real security - just keeps strangers out. The password itself is never sent or stored in the lobby.
static uint64_t HashPassword(uint64_t lobby, const std::string& pw) {
    if (pw.empty()) return 0;
    uint64_t h = 1469598103934665603ULL;
    auto mix = [&](uint8_t b) { h ^= b; h *= 1099511628211ULL; };
    for (int i = 0; i < 8; ++i) mix((uint8_t)(lobby >> (i * 8)));
    for (char c : pw) mix((uint8_t)c);
    return h ? h : 1;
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
static PlayerInfo* HostPlayer() {
    for (auto& p : s_players) if (p.isHost) return &p;
    return nullptr;
}

static void SendTo(SteamApi* s, uint64_t id, const void* data, uint32_t size, int type = kSendUnreliable) {
    s->SendP2PPacket(s->net, id, data, size, type, 0);
}

static void WriteLobbyData(SteamApi* s) {
    if (!s_isHost || !s_lobby) return;
    char n[8];
    snprintf(n, sizeof(n), "%d", (int)s_players.size());
    s->SetLobbyData(s->mm, s_lobby, "game", kGameTag);
    s->SetLobbyData(s->mm, s_lobby, "coop_ver", COOP_VERSION);
    s->SetLobbyData(s->mm, s_lobby, "name", s_settings.name.c_str());
    s->SetLobbyData(s->mm, s_lobby, "host_name", SteamPersonaName());
    s->SetLobbyData(s->mm, s_lobby, "pw", s_settings.password.empty() ? "0" : "1");
    s->SetLobbyData(s->mm, s_lobby, "vis", s_settings.visibility == LobbyVisibility::Public ? "public" :
                                           s_settings.visibility == LobbyVisibility::FriendsOnly ? "friends" : "invite");
    s->SetLobbyData(s->mm, s_lobby, "players", n);
    s->SetLobbyData(s->mm, s_lobby, "status", "In the main menu");   // later: map name / "Playing"
}

static void RefreshMembers(SteamApi* s) {
    uint64_t owner = s->GetLobbyOwner(s->mm, s_lobby);
    int n = s->GetNumLobbyMembers(s->mm, s_lobby);
    std::vector<PlayerInfo> now;
    for (int i = 0; i < n; ++i) {
        uint64_t id = s->GetLobbyMemberByIndex(s->mm, s_lobby, i);
        PlayerInfo pi;
        bool isNew = true;
        if (PlayerInfo* old = FindPlayer(id)) { pi = *old; isNew = false; }
        pi.steamId = id;
        const char* nm = s->GetFriendPersonaName(s->friends, id);
        pi.name = (nm && *nm) ? nm : "(joining)";
        pi.isHost = (id == owner);
        pi.isLocal = (id == s_self);
        if (pi.isLocal || pi.isHost) pi.welcomed = pi.welcomed || pi.isLocal || pi.isHost;
        if (isNew && !pi.isLocal) {
            s->AcceptP2PSessionWithUser(s->net, id);
            Log("Session: player entered the lobby");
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
    // The host left: Steam hands the lobby to someone else. Game sync can't continue without the host's world.
    if (!s_isHost && owner == s_self && s_state == SessionState::InLobby) {
        s_isHost = true;
        Log("Session: the host left - this player now owns the lobby");
    }
    WriteLobbyData(s);
}

static void EnteredLobby(SteamApi* s, uint64_t lobby, bool asHost) {
    s_lobby = lobby;
    s_players.clear();
    s_isHost = asHost;
    if (!asHost) {
        const char* v = s->GetLobbyData(s->mm, lobby, "coop_ver");
        const char* tag = s->GetLobbyData(s->mm, lobby, "game");
        if (!tag || strcmp(tag, kGameTag) != 0 || !v || strcmp(v, COOP_VERSION) != 0) {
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
    if (asHost) {
        SetStatus(SessionState::InLobby, "Hosting a co-op session");
        return;
    }
    const char* pw = s->GetLobbyData(s->mm, lobby, "pw");
    s_waitingForPassword = (pw && strcmp(pw, "1") == 0 && s_joinPassword.empty());
    s_handshakeStart = GetTickCount();
    s_lastHello = 0;
    SetStatus(SessionState::Handshake, s_waitingForPassword ? "This session has a password." : "Connecting to the host...");
}

static void SendHello(SteamApi* s) {
    PlayerInfo* host = HostPlayer();
    if (!host) return;
    PktHello pk{};
    pk.h = { kMagic, kProto, PKT_HELLO };
    strncpy(pk.version, COOP_VERSION, sizeof(pk.version) - 1);
    pk.passwordHash = HashPassword(s_lobby, s_joinPassword);
    SendTo(s, host->steamId, &pk, sizeof(pk), kSendReliable);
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

static void PollLobbyList(SteamApi* s) {
    if (s_listCall) {
        bool failed = false;
        if (s->IsAPICallCompleted(s->utils, s_listCall, &failed)) {
            LobbyMatchList_t r{};
            bool ok = s->GetAPICallResult(s->utils, s_listCall, &r, sizeof(r), 510, &failed) && !failed;
            s_listCall = 0;
            s_list.clear();
            std::vector<uint64_t> ids;
            if (ok) for (uint32_t i = 0; i < r.count; ++i) ids.push_back(s->GetLobbyByIndex(s->mm, (int)i));
            for (uint64_t f : s_friendLobbies) {
                bool dup = false;
                for (uint64_t x : ids) dup |= (x == f);
                if (!dup) ids.push_back(f);
            }
            for (uint64_t id : ids) { LobbyListing l; l.lobby = id; s_list.push_back(l); }
            Log("Session: lobby finder found %d session(s)", (int)s_list.size());
        }
    }
    // Fill in / refresh details (friends' lobbies arrive a moment after RequestLobbyData).
    for (auto& l : s_list) {
        auto get = [&](const char* k) { const char* v = s->GetLobbyData(s->mm, l.lobby, k); return std::string(v ? v : ""); };
        l.name = get("name");
        l.hostName = get("host_name");
        l.version = get("coop_ver");
        l.status = get("status");
        l.players = atoi(get("players").c_str());
        l.hasPassword = get("pw") == "1";
        l.friendsOnly = get("vis") != "public";
        l.versionOk = (l.version == COOP_VERSION);
        if (get("game") != kGameTag) l.name.clear();   // not ours (or data not arrived yet)
    }
}

static void ReadPackets(SteamApi* s) {
    uint32_t size = 0;
    static std::vector<uint8_t> bufv(sizeof(PktFileChunkHdr) + kChunk + 64);
    uint8_t* buf = bufv.data();
    while (s->IsP2PPacketAvailable(s->net, &size, 0)) {
        uint64_t from = 0;
        if (!s->ReadP2PPacket(s->net, buf, (uint32_t)bufv.size(), &size, &from, 0)) break;
        if (size > bufv.size()) continue;
        PlayerInfo* p = FindPlayer(from);
        if (!p || p->isLocal) continue;                                  // only lobby members
        if (size < sizeof(PktHeader)) continue;
        PktHeader* h = (PktHeader*)buf;
        if (h->magic != kMagic || h->proto != kProto) continue;

        if (h->type == PKT_HELLO && s_isHost && size == sizeof(PktHello)) {
            PktHello* pk = (PktHello*)buf;
            pk->version[sizeof(pk->version) - 1] = 0;
            uint8_t reason = 0;
            int welcomed = 0;
            for (auto& q : s_players) welcomed += q.welcomed ? 1 : 0;
            if (strcmp(pk->version, COOP_VERSION) != 0) reason = REJECT_VERSION;
            else if (pk->passwordHash != HashPassword(s_lobby, s_settings.password)) reason = REJECT_PASSWORD;
            else if (!p->welcomed && welcomed >= kMaxPlayers) reason = REJECT_FULL;
            if (reason) {
                PktReject rj{ { kMagic, kProto, PKT_REJECT }, reason };
                SendTo(s, from, &rj, sizeof(rj), kSendReliable);
                Log("Session: refused a player (reason %d)", reason);
            } else {
                if (!p->welcomed) { Log("Session: welcomed a player"); s_regather = true; }
                p->welcomed = true;
                PktHeader w{ kMagic, kProto, PKT_WELCOME };
                SendTo(s, from, &w, sizeof(w), kSendReliable);
            }
            continue;
        }
        if (h->type == PKT_WELCOME && !s_isHost && p->isHost && s_state == SessionState::Handshake) {
            for (auto& q : s_players) q.welcomed = true;   // the host vouches for everyone it lets in
            SetStatus(SessionState::InLobby, "In a co-op session");
            continue;
        }
        if (h->type == PKT_REJECT && !s_isHost && p->isHost && size == sizeof(PktReject)) {
            uint8_t r = ((PktReject*)buf)->reason;
            SessionLeave();
            SetStatus(SessionState::Failed, r == REJECT_PASSWORD ? "Wrong password." :
                                            r == REJECT_FULL ? "That session is full (4 players)." :
                                            "The host has a different co-op mod version.");
            continue;
        }
        if (!p->welcomed && !p->isHost) continue;                       // no game data from unchecked players
        if (h->type == PKT_STATE) {
            PlayerState st;
            if (DecodeState(buf, size, st)) StoreRemote(from, p->name, st, p->isHost);
            continue;
        }
        if (h->type == PKT_GATHER && p->isHost && !s_isHost) {
            GatherMsg g;
            if (DecodeGather(buf, size, g)) { std::lock_guard<std::mutex> l(s_gmx); s_gathersIn.push_back(g); }
            continue;
        }
        if (h->type == PKT_SYNC_REQ && s_isHost && size == sizeof(PktHeader)) { SyncOnRequest(from); continue; }
        if ((h->type == PKT_FILE_BEGIN || h->type == PKT_FILE_CHUNK) && !s_isHost && p->isHost) { SyncOnPacket(from, buf, size); continue; }
        if (h->type == PKT_ENEMY_INFO || h->type == PKT_ENEMY_STATE || h->type == PKT_ENEMY_HIT) {
            // enemy info/state only from the host; hits only to the host. Content is checked by the game-thread code.
            bool ok = (h->type == PKT_ENEMY_HIT) ? (s_isHost && !p->isHost) : (!s_isHost && p->isHost);
            if (!ok || size > 4096) continue;
            std::lock_guard<std::mutex> l(s_gmx);
            if (h->type == PKT_ENEMY_STATE) {   // only the newest position update matters
                for (auto it = s_enemyIn.begin(); it != s_enemyIn.end();)
                    if (it->size() > 5 && (*it)[5] == PKT_ENEMY_STATE) it = s_enemyIn.erase(it); else ++it;
            }
            if (s_enemyIn.size() < 256) s_enemyIn.emplace_back((const unsigned char*)buf, (const unsigned char*)buf + size);
            continue;
        }
        if (h->type == PKT_ITEM) {
            ItemMsg m;
            if (!DecodeItem(buf, size, m)) continue;
            if (s_isHost) { for (auto& q : s_players) if (!q.isLocal && q.welcomed && q.steamId != from) SendTo(s, q.steamId, buf, size, kSendReliable); }
            else if (!p->isHost) continue;
            std::lock_guard<std::mutex> l(s_gmx);
            if (s_itemsIn.size() < 64) s_itemsIn.push_back(m);
            continue;
        }
        if (h->type == PKT_SCRIPT) {
            ScriptMsg m;
            if (!DecodeScript(buf, size, m)) continue;
            if (s_isHost) {   // from a client: run it here and pass it on to the other clients
                for (auto& q : s_players) if (!q.isLocal && q.welcomed && q.steamId != from) SendTo(s, q.steamId, buf, size, kSendReliable);
            } else if (!p->isHost) continue;
            std::lock_guard<std::mutex> l(s_gmx);
            if (s_scriptsIn.size() < 64) s_scriptsIn.push_back(m);
            continue;
        }
        if (h->type == PKT_TRAVEL) {
            // from the host: everyone follows; from a client (to the host): the host goes there, then tells everyone
            TravelMsg t;
            if ((p->isHost || s_isHost) && DecodeTravel(buf, size, t)) { std::lock_guard<std::mutex> l(s_gmx); s_travelsIn.push_back(t); }
            continue;
        }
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

static void SessionTickInner();
static void FlushOutgoing(SteamApi* s);
static void UpdateSharedFlags();
void SessionTick() {
    SessionTickInner();
    UpdateSharedFlags();
}

static void SessionTickInner() {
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
    if (join) SessionJoin(join, "");
    PollCallResult(s);
    PollLobbyList(s);
    if (s_state != SessionState::InLobby && s_state != SessionState::Handshake) return;

    for (uint64_t id : reqs) if (FindPlayer(id)) s->AcceptP2PSessionWithUser(s->net, id);
    DWORD now = GetTickCount();
    if (now - s_lastRefresh > 1000) { s_lastRefresh = now; RefreshMembers(s); }
    ReadPackets(s);
    if (s_state == SessionState::Handshake && !s_waitingForPassword) {
        if (now - s_lastHello > 1000) { s_lastHello = now; SendHello(s); }
        if (now - s_handshakeStart > 15000) {
            SessionLeave();
            SetStatus(SessionState::Failed, "The host didn't answer. They may not have the co-op mod running.");
            return;
        }
    }
    FlushOutgoing(s);
    if (s_state == SessionState::InLobby) {
        std::vector<uint64_t> clients;
        for (auto& p : s_players) if (!p.isLocal && p.welcomed && !p.isHost) clients.push_back(p.steamId);
        SyncTick(s_isHost, clients, [](uint64_t to, const void* d, uint32_t n) { if (SteamApi* st = Steam()) st->SendP2PPacket(st->net, to, d, n, 2 /*reliable*/, 0); });
    }
    if (s_state == SessionState::InLobby && now - s_lastStateSend >= 50) {
        s_lastStateSend = now;
        PlayerState st; bool have;
        { std::lock_guard<std::mutex> l(s_gmx); st = s_localState; have = s_haveLocal; }
        if (have) {
            PktState pk = EncodeState(st);
            for (auto& p : s_players) if (!p.isLocal && p.welcomed) SendTo(s, p.steamId, &pk, sizeof(pk));
        }
    }
    {   // forget players who left
        std::lock_guard<std::mutex> l(s_gmx);
        for (size_t i = 0; i < s_remotes.size();) {
            if (!FindPlayer(s_remotes[i].steamId)) s_remotes.erase(s_remotes.begin() + i); else ++i;
        }
    }
    if (s_state == SessionState::InLobby && now - s_lastPing > 500) {
        s_lastPing = now;
        PktPing pk{ { kMagic, kProto, PKT_PING }, ++s_seq, now };
        for (auto& p : s_players) if (!p.isLocal && p.welcomed) SendTo(s, p.steamId, &pk, sizeof(pk));
    }
}

static int SteamLobbyType(LobbyVisibility v) {
    return v == LobbyVisibility::Public ? 2 : v == LobbyVisibility::FriendsOnly ? 1 : 0;
}

void SessionHost(const LobbySettings& settings) {
    SteamApi* s = Steam();
    if (!s || s_state == SessionState::Creating || s_state == SessionState::Joining) return;
    if (s_lobby) SessionLeave();
    s_settings = settings;
    if (s_settings.name.empty()) s_settings.name = std::string(SteamPersonaName()) + "'s game";
    s_pendingCall = s->CreateLobby(s->mm, SteamLobbyType(s_settings.visibility), kMaxPlayers);
    SetStatus(SessionState::Creating, "Creating a co-op session...");
}

void SessionApplySettings(const LobbySettings& settings) {
    SteamApi* s = Steam();
    s_settings = settings;
    if (s_settings.name.empty()) s_settings.name = std::string(SteamPersonaName()) + "'s game";
    if (!s || !s_isHost || !s_lobby) return;
    s->SetLobbyType(s->mm, s_lobby, SteamLobbyType(s_settings.visibility));
    WriteLobbyData(s);
    Log("Session: lobby settings changed");
}

LobbySettings SessionGetSettings() { return s_settings; }

void SessionInviteFriends() {
    SteamApi* s = Steam();
    if (s && s_lobby) s->ActivateGameOverlayInviteDialog(s->friends, s_lobby);
}

void SessionJoin(uint64_t lobby, const std::string& password) {
    SteamApi* s = Steam();
    if (!s || !lobby || lobby == s_lobby) return;
    if (s_lobby) SessionLeave();
    s_joinPassword = password;
    s_waitingForPassword = false;
    s_pendingCall = s->JoinLobby(s->mm, lobby);
    SetStatus(SessionState::Joining, "Joining a session...");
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
    s_isHost = false;
    s_waitingForPassword = false;
    s_players.clear();
    { std::lock_guard<std::mutex> l(s_gmx); s_remotes.clear(); s_gathersIn.clear(); s_travelsIn.clear(); s_scriptsIn.clear(); s_itemsIn.clear(); s_outQueue.clear(); s_enemyIn.clear(); }
    SyncReset();
    SetStatus(SessionState::Offline, "Not in a co-op session");
}

void SessionRefreshLobbyList() {
    SteamApi* s = Steam();
    if (!s || s_listCall) return;
    // Friends' sessions (friends-only lobbies don't show up in the public search).
    s_friendLobbies.clear();
    int n = s->GetFriendCount(s->friends, 4 /* immediate friends */);
    for (int i = 0; i < n; ++i) {
        uint64_t f = s->GetFriendByIndex(s->friends, i, 4);
        FriendGameInfo_t g{};
        if (s->GetFriendGamePlayed(s->friends, f, &g) && (g.gameId & 0xFFFFFF) == kBioShockAppId && g.lobby) {
            s->RequestLobbyData(s->mm, g.lobby);
            s_friendLobbies.push_back(g.lobby);
        }
    }
    // Public sessions anywhere in the world, running this mod.
    s->AddRequestLobbyListStringFilter(s->mm, "game", kGameTag, 0 /* equal */);
    s->AddRequestLobbyListDistanceFilter(s->mm, 3 /* worldwide */);
    s->AddRequestLobbyListResultCountFilter(s->mm, 50);
    s_listCall = s->RequestLobbyList(s->mm);
}

bool SessionLobbyListBusy() { return s_listCall != 0; }
std::vector<LobbyListing> SessionLobbyList() {
    std::vector<LobbyListing> out;
    for (auto& l : s_list) if (!l.name.empty() && l.lobby != s_lobby) out.push_back(l);
    return out;
}

bool SessionWaitingForPassword() { return s_waitingForPassword; }
void SessionSubmitPassword(const std::string& pw) {
    s_joinPassword = pw;
    s_waitingForPassword = false;
    s_lastHello = 0;
    s_handshakeStart = GetTickCount();
    SetStatus(SessionState::Handshake, "Connecting to the host...");
}

SessionState SessionGetState() { return s_state; }
const char* SessionStatusText() { return s_status; }
bool SessionIsHost() { return s_isHost; }
std::vector<PlayerInfo> SessionPlayers() { return s_players; }

// ---------- game-thread side ----------
void SessionPublishLocal(const PlayerState& st) {
    std::lock_guard<std::mutex> l(s_gmx);
    s_localState = st;
    s_haveLocal = true;
}

std::vector<RemotePlayer> SessionRemotes() {
    std::lock_guard<std::mutex> l(s_gmx);
    std::vector<RemotePlayer> out = s_remotes;
    for (auto& r : out) { auto it = s_slots.find(r.steamId); r.slot = it != s_slots.end() ? it->second : -1; }
    return out;
}

static void Queue(bool toHostOnly, const void* data, size_t size, bool unreliable = false) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_outQueue.size() < 256) s_outQueue.push_back({ toHostOnly, std::vector<unsigned char>((const unsigned char*)data, (const unsigned char*)data + size), unreliable });
}

void SessionSendEnemy(const void* data, size_t size, bool unreliable) {
    if (!s_active || size < sizeof(PktHeader)) return;
    Queue(s_localSlot != 0, data, size, unreliable);   // clients -> host (hits); host -> everyone (info/state)
}

bool SessionPopEnemy(std::vector<unsigned char>& out) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_enemyIn.empty()) return false;
    out.swap(s_enemyIn.front());
    s_enemyIn.pop_front();
    return true;
}

void SessionSendGather(const GatherMsg& g) {
    if (!s_active || s_localSlot != 0) return;
    PktGather pk = EncodeGather(g);
    Queue(false, &pk, sizeof(pk));
}

void SessionSendTravel(const TravelMsg& t) {
    if (!s_active || !TravelUrlSafe(t.url)) return;
    PktTravel pk = EncodeTravel(t);
    Queue(s_localSlot != 0, &pk, sizeof(pk));   // clients tell the host; the host tells everyone
}

void SessionSendScript(const ScriptMsg& m) {
    if (!s_active) return;
    PktScript pk = EncodeScript(m);
    Queue(s_localSlot != 0, &pk, sizeof(pk));   // clients tell the host (it passes it on); the host tells everyone
}

bool SessionPopScript(ScriptMsg& out) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_scriptsIn.empty()) return false;
    out = s_scriptsIn.front();
    s_scriptsIn.erase(s_scriptsIn.begin());
    return true;
}

void SessionSendItem(const ItemMsg& m) {
    if (!s_active) return;
    PktItem pk = EncodeItem(m);
    Queue(s_localSlot != 0, &pk, sizeof(pk));
}

bool SessionPopItem(ItemMsg& out) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_itemsIn.empty()) return false;
    out = s_itemsIn.front();
    s_itemsIn.erase(s_itemsIn.begin());
    return true;
}

void SessionRequestSync() {
    if (!s_active || s_localSlot == 0) return;
    PktHeader h{ kMagic, kProto, PKT_SYNC_REQ };
    Queue(true, &h, sizeof(h));
}

bool SessionPopTravel(TravelMsg& out) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_travelsIn.empty()) return false;
    out = s_travelsIn.front();
    s_travelsIn.erase(s_travelsIn.begin());
    return true;
}

static void FlushOutgoing(SteamApi* s) {
    std::vector<Outgoing> out;
    { std::lock_guard<std::mutex> l(s_gmx); out.swap(s_outQueue); }
    if (s_state != SessionState::InLobby) return;
    for (auto& o : out)
        for (auto& p : s_players) {
            if (p.isLocal || (!p.welcomed && !p.isHost)) continue;
            if (o.toHostOnly && !p.isHost) continue;
            SendTo(s, p.steamId, o.bytes.data(), (uint32_t)o.bytes.size(), o.unreliable ? kSendUnreliable : kSendReliable);
        }
}

bool SessionPopGather(GatherMsg& out) {
    std::lock_guard<std::mutex> l(s_gmx);
    if (s_gathersIn.empty()) return false;
    out = s_gathersIn.front();
    s_gathersIn.erase(s_gathersIn.begin());
    return true;
}

bool SessionTakeRegather() { bool r = s_regather; s_regather = false; return r; }

int SessionLocalSlot() { return s_localSlot.load(); }
bool SessionActive() { return s_active.load(); }

static void UpdateSharedFlags() {
    // host = 0, then the others in lobby order (the same order on every PC)
    int slot = 0, n = 1;
    std::map<uint64_t, int> slots;
    for (auto& p : s_players) {
        if (p.isHost) { slots[p.steamId] = 0; continue; }
        if (p.isLocal) slot = n;
        slots[p.steamId] = n++;
    }
    s_localSlot = slot;
    { std::lock_guard<std::mutex> l(s_gmx); s_slots.swap(slots); }
    s_active = (s_state == SessionState::InLobby);
}
