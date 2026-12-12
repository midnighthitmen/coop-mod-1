#pragma once
// Uses the steam_api.dll the game already loaded and started. We never start or shut down Steam ourselves.
// Steam "flat" C API (SDK interfaces SteamFriends017, SteamMatchMaking009, SteamNetworking006, ...).
#include <cstdint>

using SteamAPICall_t = uint64_t;

struct SteamApi {
    bool ok = false;
    void* friends = nullptr; void* mm = nullptr; void* utils = nullptr; void* user = nullptr; void* net = nullptr;

    // ISteamFriends
    const char* (__cdecl* GetPersonaName)(void*) = nullptr;
    const char* (__cdecl* GetFriendPersonaName)(void*, uint64_t) = nullptr;
    void (__cdecl* ActivateGameOverlayInviteDialog)(void*, uint64_t) = nullptr;
    int (__cdecl* GetFriendCount)(void*, int) = nullptr;
    uint64_t (__cdecl* GetFriendByIndex)(void*, int, int) = nullptr;
    bool (__cdecl* GetFriendGamePlayed)(void*, uint64_t, void*) = nullptr;
    bool (__cdecl* SetRichPresence)(void*, const char*, const char*) = nullptr;
    void (__cdecl* ClearRichPresence)(void*) = nullptr;
    // ISteamMatchmaking
    SteamAPICall_t (__cdecl* CreateLobby)(void*, int, int) = nullptr;
    SteamAPICall_t (__cdecl* JoinLobby)(void*, uint64_t) = nullptr;
    void (__cdecl* LeaveLobby)(void*, uint64_t) = nullptr;
    int (__cdecl* GetNumLobbyMembers)(void*, uint64_t) = nullptr;
    uint64_t (__cdecl* GetLobbyMemberByIndex)(void*, uint64_t, int) = nullptr;
    bool (__cdecl* SetLobbyData)(void*, uint64_t, const char*, const char*) = nullptr;
    const char* (__cdecl* GetLobbyData)(void*, uint64_t, const char*) = nullptr;
    uint64_t (__cdecl* GetLobbyOwner)(void*, uint64_t) = nullptr;
    SteamAPICall_t (__cdecl* RequestLobbyList)(void*) = nullptr;
    void (__cdecl* AddRequestLobbyListStringFilter)(void*, const char*, const char*, int) = nullptr;
    void (__cdecl* AddRequestLobbyListDistanceFilter)(void*, int) = nullptr;
    void (__cdecl* AddRequestLobbyListResultCountFilter)(void*, int) = nullptr;
    uint64_t (__cdecl* GetLobbyByIndex)(void*, int) = nullptr;
    bool (__cdecl* SetLobbyType)(void*, uint64_t, int) = nullptr;
    bool (__cdecl* SetLobbyJoinable)(void*, uint64_t, bool) = nullptr;
    bool (__cdecl* RequestLobbyData)(void*, uint64_t) = nullptr;
    // ISteamUtils
    bool (__cdecl* IsAPICallCompleted)(void*, SteamAPICall_t, bool*) = nullptr;
    bool (__cdecl* GetAPICallResult)(void*, SteamAPICall_t, void*, int, int, bool*) = nullptr;
    // ISteamUser
    uint64_t (__cdecl* GetSteamID)(void*) = nullptr;
    // ISteamNetworking (classic P2P)
    bool (__cdecl* SendP2PPacket)(void*, uint64_t, const void*, uint32_t, int, int) = nullptr;
    bool (__cdecl* IsP2PPacketAvailable)(void*, uint32_t*, int) = nullptr;
    bool (__cdecl* ReadP2PPacket)(void*, void*, uint32_t, uint32_t*, uint64_t*, int) = nullptr;
    bool (__cdecl* AcceptP2PSessionWithUser)(void*, uint64_t) = nullptr;
    bool (__cdecl* CloseP2PSessionWithUser)(void*, uint64_t) = nullptr;
    // callbacks
    void (__cdecl* RegisterCallback)(void*, int) = nullptr;
};

// Returns the API once Steam is up (null until then). Safe to call every frame.
SteamApi* Steam();
bool SteamReady();
const char* SteamPersonaName(); // the local player's Steam display name, or "" if Steam isn't ready
