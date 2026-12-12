#include <windows.h>
#include "steam.h"
#include "log.h"

static SteamApi s_api;
static bool s_resolved = false, s_resolveFailed = false;

template <class T> static bool Get(HMODULE h, T& out, const char* name) {
    out = (T)GetProcAddress(h, name);
    if (!out) Log("Steam: missing export %s", name);
    return out != nullptr;
}

static bool Resolve() {
    HMODULE h = GetModuleHandleW(L"steam_api.dll");
    if (!h) return false;
    using Accessor = void* (__cdecl*)();
    Accessor fr, mm, ut, us, nw;
    bool ok = Get(h, fr, "SteamAPI_SteamFriends_v017") & Get(h, mm, "SteamAPI_SteamMatchmaking_v009") &
              Get(h, ut, "SteamAPI_SteamUtils_v009") & Get(h, us, "SteamAPI_SteamUser_v020") &
              Get(h, nw, "SteamAPI_SteamNetworking_v006");
    SteamApi& a = s_api;
    ok &= Get(h, a.GetPersonaName, "SteamAPI_ISteamFriends_GetPersonaName");
    ok &= Get(h, a.GetFriendPersonaName, "SteamAPI_ISteamFriends_GetFriendPersonaName");
    ok &= Get(h, a.ActivateGameOverlayInviteDialog, "SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog");
    ok &= Get(h, a.GetFriendCount, "SteamAPI_ISteamFriends_GetFriendCount");
    ok &= Get(h, a.GetFriendByIndex, "SteamAPI_ISteamFriends_GetFriendByIndex");
    ok &= Get(h, a.GetFriendGamePlayed, "SteamAPI_ISteamFriends_GetFriendGamePlayed");
    ok &= Get(h, a.SetRichPresence, "SteamAPI_ISteamFriends_SetRichPresence");
    ok &= Get(h, a.ClearRichPresence, "SteamAPI_ISteamFriends_ClearRichPresence");
    ok &= Get(h, a.CreateLobby, "SteamAPI_ISteamMatchmaking_CreateLobby");
    ok &= Get(h, a.JoinLobby, "SteamAPI_ISteamMatchmaking_JoinLobby");
    ok &= Get(h, a.LeaveLobby, "SteamAPI_ISteamMatchmaking_LeaveLobby");
    ok &= Get(h, a.GetNumLobbyMembers, "SteamAPI_ISteamMatchmaking_GetNumLobbyMembers");
    ok &= Get(h, a.GetLobbyMemberByIndex, "SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex");
    ok &= Get(h, a.SetLobbyData, "SteamAPI_ISteamMatchmaking_SetLobbyData");
    ok &= Get(h, a.GetLobbyData, "SteamAPI_ISteamMatchmaking_GetLobbyData");
    ok &= Get(h, a.GetLobbyOwner, "SteamAPI_ISteamMatchmaking_GetLobbyOwner");
    ok &= Get(h, a.RequestLobbyList, "SteamAPI_ISteamMatchmaking_RequestLobbyList");
    ok &= Get(h, a.AddRequestLobbyListStringFilter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListStringFilter");
    ok &= Get(h, a.AddRequestLobbyListDistanceFilter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListDistanceFilter");
    ok &= Get(h, a.AddRequestLobbyListResultCountFilter, "SteamAPI_ISteamMatchmaking_AddRequestLobbyListResultCountFilter");
    ok &= Get(h, a.GetLobbyByIndex, "SteamAPI_ISteamMatchmaking_GetLobbyByIndex");
    ok &= Get(h, a.SetLobbyType, "SteamAPI_ISteamMatchmaking_SetLobbyType");
    ok &= Get(h, a.SetLobbyJoinable, "SteamAPI_ISteamMatchmaking_SetLobbyJoinable");
    ok &= Get(h, a.RequestLobbyData, "SteamAPI_ISteamMatchmaking_RequestLobbyData");
    ok &= Get(h, a.IsAPICallCompleted, "SteamAPI_ISteamUtils_IsAPICallCompleted");
    ok &= Get(h, a.GetAPICallResult, "SteamAPI_ISteamUtils_GetAPICallResult");
    ok &= Get(h, a.GetSteamID, "SteamAPI_ISteamUser_GetSteamID");
    ok &= Get(h, a.SendP2PPacket, "SteamAPI_ISteamNetworking_SendP2PPacket");
    ok &= Get(h, a.IsP2PPacketAvailable, "SteamAPI_ISteamNetworking_IsP2PPacketAvailable");
    ok &= Get(h, a.ReadP2PPacket, "SteamAPI_ISteamNetworking_ReadP2PPacket");
    ok &= Get(h, a.AcceptP2PSessionWithUser, "SteamAPI_ISteamNetworking_AcceptP2PSessionWithUser");
    ok &= Get(h, a.CloseP2PSessionWithUser, "SteamAPI_ISteamNetworking_CloseP2PSessionWithUser");
    ok &= Get(h, a.RegisterCallback, "SteamAPI_RegisterCallback");
    if (!ok) { s_resolveFailed = true; return false; }
    a.friends = fr(); a.mm = mm(); a.utils = ut(); a.user = us(); a.net = nw();
    if (!a.friends || !a.mm || !a.utils || !a.user || !a.net) return false;   // Steam not started yet: try again later
    a.ok = true;
    Log("Steam: API ready");
    return true;
}

SteamApi* Steam() {
    if (!s_resolved && !s_resolveFailed) s_resolved = Resolve();
    return s_resolved ? &s_api : nullptr;
}

bool SteamReady() { return Steam() != nullptr; }

const char* SteamPersonaName() {
    SteamApi* s = Steam();
    if (!s) return "";
    const char* n = s->GetPersonaName(s->friends);
    return n ? n : "";
}
