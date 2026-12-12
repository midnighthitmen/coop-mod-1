#pragma once
// Uses the steam_api.dll the game already loaded and started. We never start or shut down Steam ourselves.
bool SteamReady();
const char* SteamPersonaName(); // the local player's Steam display name, or "" if Steam isn't ready
