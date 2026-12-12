#pragma once
// Co-op session: a Steam lobby (max 4) + Steam P2P packets between the members.
// Joining is a two-step handshake: enter the Steam lobby, then the host's mod checks version + password
// and welcomes the player. Players the host hasn't welcomed get no game data.
#include <cstdint>
#include <string>
#include <vector>
#include "protocol.h"

constexpr int kMaxPlayers = 4;

enum class SessionState { Offline, Creating, Joining, Handshake, InLobby, Failed };
enum class LobbyVisibility { Public = 0, FriendsOnly = 1, InviteOnly = 2 };

struct PlayerInfo {
    uint64_t steamId = 0;
    std::string name;
    bool isHost = false;
    bool isLocal = false;
    bool welcomed = false;    // passed the host's version/password check
    int pingMs = -1;          // -1 = no reply yet
};

struct LobbySettings {
    std::string name;         // shown in the lobby finder
    LobbyVisibility visibility = LobbyVisibility::FriendsOnly;
    std::string password;     // empty = no password
};

struct LobbyListing {
    uint64_t lobby = 0;
    std::string name, hostName, version, status;
    int players = 0;
    bool hasPassword = false;
    bool friendsOnly = false;
    bool versionOk = true;
};

void SessionInit();          // reads "+connect_lobby <id>" from the command line (Steam invite while game was closed)
void SessionTick();          // call once per frame
void SessionHost(const LobbySettings& s);
void SessionApplySettings(const LobbySettings& s);   // host: change name/visibility/password while hosting
LobbySettings SessionGetSettings();
void SessionInviteFriends(); // opens Steam's invite window
void SessionLeave();
void SessionJoin(uint64_t lobby, const std::string& password);
SessionState SessionGetState();
const char* SessionStatusText();
bool SessionIsHost();
std::vector<PlayerInfo> SessionPlayers();

// Lobby finder
void SessionRefreshLobbyList();
bool SessionLobbyListBusy();
std::vector<LobbyListing> SessionLobbyList();

// Password prompt: joined a passworded lobby (e.g. from an invite) without typing a password yet.
bool SessionWaitingForPassword();
void SessionSubmitPassword(const std::string& password);

// ---------- used by the game-thread code (world.cpp) ----------
struct RemotePlayer {
    uint64_t steamId = 0;
    std::string name;
    PlayerState state;
    unsigned long recvMs = 0;   // GetTickCount() when the last state arrived
    bool isHost = false;
    int slot = -1;              // 0 = host, 1..3 = the others (same numbers on every PC)
};
bool SessionActive();                         // in a session and welcomed
void SessionPublishLocal(const PlayerState& st);
std::vector<RemotePlayer> SessionRemotes();
void SessionSendGather(const GatherMsg& g);   // host only
bool SessionPopGather(GatherMsg& out);        // clients: next gather from the host
bool SessionTakeRegather();                   // host: someone new arrived, send a gather again
int SessionLocalSlot();
void SessionSendTravel(const TravelMsg& t);   // client -> host, host -> everyone
bool SessionPopTravel(TravelMsg& out);
void SessionRequestSync();
void SessionSendScript(const ScriptMsg& m);
bool SessionPopScript(ScriptMsg& out);
void SessionSendItem(const ItemMsg& m);
bool SessionPopItem(ItemMsg& out);
void SessionSendEnemy(const void* data, size_t size, bool unreliable);   // enemy packets (see protocol.h)
bool SessionPopEnemy(std::vector<unsigned char>& out);                    // client: ask the host for its game (save) to load                       // 0 = host, 1..3 = others
