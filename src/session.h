#pragma once
// Co-op session: a Steam lobby (friends only, max 4) + Steam P2P packets between the members.
#include <cstdint>
#include <string>
#include <vector>

constexpr int kMaxPlayers = 4;

enum class SessionState { Offline, Creating, Joining, InLobby, Failed };

struct PlayerInfo {
    uint64_t steamId = 0;
    std::string name;
    bool isHost = false;
    bool isLocal = false;
    int pingMs = -1;          // -1 = no reply yet
    bool versionOk = true;    // same mod version as us
};

void SessionInit();          // reads "+connect_lobby <id>" from the command line (Steam invite while game was closed)
void SessionTick();          // call once per frame
void SessionHost();
void SessionInviteFriends(); // opens Steam's invite window
void SessionLeave();
SessionState SessionGetState();
const char* SessionStatusText();
std::vector<PlayerInfo> SessionPlayers();
