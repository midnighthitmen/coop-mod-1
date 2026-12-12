#pragma once
// What co-op players send each other. Numbers only; every message has a fixed size and is checked on arrival.
#include <cstdint>
#include <cstring>
#include "ghost.h"

constexpr uint32_t kMagic = 0x4F435342; // "BSCO"
constexpr uint8_t kProto = 3;           // bump when any message changes

enum : uint8_t {
    PKT_PING = 1, PKT_PONG = 2, PKT_HELLO = 3, PKT_WELCOME = 4, PKT_REJECT = 5,
    PKT_STATE = 6,     // a player's position/view, ~20 times a second
    PKT_GATHER = 7,    // host -> everyone: "spawn around me here" (level start, after a cutscene, someone joined)
    PKT_TRAVEL = 8,
    PKT_SYNC_REQ = 9,   // client -> host: "send me your game so I can join it"
    PKT_FILE_BEGIN = 10,// host -> client: a save file follows
    PKT_FILE_CHUNK = 11,
    PKT_SCRIPT = 12,
    PKT_ITEM = 13,      // a player picked up a quest item / audio diary: everyone gets one    // a level script (scripted sequence) a player set off: run it for everyone    // level change: client -> host ("I triggered a level change"), host -> everyone ("go here")
};

enum : uint8_t {
    STATE_IN_LEVEL = 1,     // has a body in a level
    STATE_HAS_CONTROL = 2,  // can move (not in a cutscene / movement locked)
    STATE_CROUCHED = 4,
};

#pragma pack(push, 1)
struct PktHeader { uint32_t magic; uint8_t proto; uint8_t type; };

struct PlayerState {
    uint32_t seq = 0;
    char level[32] = {};     // map name, e.g. "0-Lighthouse"
    Vec3 loc;                // body position
    Vec3 vel;
    int16_t viewPitch = 0;   // where they're looking (Unreal units)
    uint16_t viewYaw = 0;
    uint8_t flags = 0;
};

struct PktState { PktHeader h; PlayerState s; };

struct GatherMsg {
    uint32_t id = 0;         // increases each time; clients act on each new one once
    char level[32] = {};
    Vec3 loc;
    uint16_t yaw = 0;
};
struct PktGather { PktHeader h; GatherMsg g; };
#pragma pack(pop)

inline void SetLevel(char (&dst)[32], const char* src) { strncpy(dst, src, sizeof(dst) - 1); dst[sizeof(dst) - 1] = 0; }
inline bool SameLevel(const char* a, const char* b) { return a[0] && strncmp(a, b, 32) == 0; }

// Encoding used for both the network and the local echo test.
inline PktState EncodeState(const PlayerState& s) { PktState p; p.h = { kMagic, kProto, PKT_STATE }; p.s = s; return p; }
inline bool DecodeState(const void* buf, uint32_t size, PlayerState& out) {
    if (size != sizeof(PktState)) return false;
    PktState p; memcpy(&p, buf, sizeof(p));
    if (p.h.magic != kMagic || p.h.proto != kProto || p.h.type != PKT_STATE) return false;
    p.s.level[31] = 0;
    // reject nonsense numbers (NaN, absurd coordinates)
    const float* f = &p.s.loc.x;
    for (int i = 0; i < 6; ++i) if (!(f[i] > -1e7f && f[i] < 1e7f)) return false;
    out = p.s;
    return true;
}
inline PktGather EncodeGather(const GatherMsg& g) { PktGather p; p.h = { kMagic, kProto, PKT_GATHER }; p.g = g; return p; }
inline bool DecodeGather(const void* buf, uint32_t size, GatherMsg& out) {
    if (size != sizeof(PktGather)) return false;
    PktGather p; memcpy(&p, buf, sizeof(p));
    if (p.h.magic != kMagic || p.h.proto != kProto || p.h.type != PKT_GATHER) return false;
    p.g.level[31] = 0;
    const float* f = &p.g.loc.x;
    for (int i = 0; i < 3; ++i) if (!(f[i] > -1e7f && f[i] < 1e7f)) return false;
    out = p.g;
    return true;
}

// ---- level change ----
#pragma pack(push, 1)
struct TravelMsg { uint32_t id = 0; char url[96] = {}; };
struct PktTravel { PktHeader h; TravelMsg t; };
#pragma pack(pop)

// Only plain level URLs are ever accepted: "Map", "Map#StartLabel", plus the options ?TRAVEL and ?quiet.
// (Never a path, a server address, or any other option.)
inline bool TravelUrlSafe(const char* u) {
    auto word = [](const char*& p, int maxLen, bool dash) {
        int n = 0;
        while (((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || (dash && *p == '-')) && n < maxLen) { ++p; ++n; }
        return n > 0;
    };
    const char* p = u;
    const char* mapStart = p;
    if (!word(p, 48, true)) return false;
    if ((p - mapStart) == 5 && _strnicmp(mapStart, "entry", 5) == 0) return false;   // never the main menu
    if (*p == '#') { ++p; if (!word(p, 48, false)) return false; }
    while (*p == '?') {
        ++p;
        if (_strnicmp(p, "TRAVEL", 6) == 0 && (p[6] == 0 || p[6] == '?')) p += 6;
        else if (_strnicmp(p, "quiet", 5) == 0 && (p[5] == 0 || p[5] == '?')) p += 5;
        else return false;
    }
    return *p == 0;
}
inline PktTravel EncodeTravel(const TravelMsg& t) { PktTravel p; p.h = { kMagic, kProto, PKT_TRAVEL }; p.t = t; return p; }
inline bool DecodeTravel(const void* buf, uint32_t size, TravelMsg& out) {
    if (size != sizeof(PktTravel)) return false;
    PktTravel p; memcpy(&p, buf, sizeof(p));
    if (p.h.magic != kMagic || p.h.proto != kProto || p.h.type != PKT_TRAVEL) return false;
    p.t.url[sizeof(p.t.url) - 1] = 0;
    if (!TravelUrlSafe(p.t.url)) return false;
    out = p.t;
    return true;
}

// ---- save files ----
enum : uint8_t { FILE_SYNC_LOAD = 1,   // load it now (joining / catching up)
                 FILE_SHARED = 2 };    // keep it (everyone gets every save)
constexpr uint32_t kMaxSaveSize = 16u << 20;
constexpr uint32_t kChunk = 60000;
#pragma pack(push, 1)
struct PktFileBegin { PktHeader h; uint32_t xfer; uint8_t kind; char name[48]; uint32_t size; uint32_t crc; };
struct PktFileChunkHdr { PktHeader h; uint32_t xfer; uint32_t offset; uint16_t len; };   // + len bytes
#pragma pack(pop)

// Save names we accept: letters, digits and _ only, then ".bsb" (e.g. 12_11_2026_23_18_28.bsb, AutoSave_MainGame.bsb).
inline bool SaveNameSafe(const char* n) {
    int i = 0;
    for (; n[i] && n[i] != '.'; ++i) {
        char c = n[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_') || i >= 40) return false;
    }
    return i > 0 && strcmp(n + i, ".bsb") == 0;
}

inline uint32_t Crc32(const unsigned char* d, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    for (size_t i = 0; i < n; ++i) { c ^= d[i]; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}

// ---- level scripts ----
#pragma pack(push, 1)
struct ScriptMsg {
    char level[32] = {};
    char label[64] = {};      // the script's label in the level (designer-given, e.g. "BathySphereRiseScript")
    char message[48] = {};    // message class that set it off (for the log and to block repeats)
    Vec3 loc;                 // where the player who set it off is (cutscenes/boss fights gather everyone there)
    uint16_t yaw = 0;
    uint8_t cinematic = 0;    // the script locks movement / starts a cinematic
};
struct PktScript { PktHeader h; ScriptMsg m; };
#pragma pack(pop)
inline bool IdentSafe(const char* s, int maxLen) {
    int n = 0;
    for (; s[n]; ++n) {
        char c = s[n];
        if (n >= maxLen || !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-')) return false;
    }
    return n > 0;
}
inline PktScript EncodeScript(const ScriptMsg& m) { PktScript p; p.h = { kMagic, kProto, PKT_SCRIPT }; p.m = m; return p; }
inline bool DecodeScript(const void* buf, uint32_t size, ScriptMsg& out) {
    if (size != sizeof(PktScript)) return false;
    PktScript p; memcpy(&p, buf, sizeof(p));
    if (p.h.magic != kMagic || p.h.proto != kProto || p.h.type != PKT_SCRIPT) return false;
    p.m.level[31] = 0; p.m.label[63] = 0; p.m.message[47] = 0;
    if (!IdentSafe(p.m.level, 31) || !IdentSafe(p.m.label, 63) || !IdentSafe(p.m.message, 47)) return false;
    const float* f = &p.m.loc.x;
    for (int i = 0; i < 3; ++i) if (!(f[i] > -1e7f && f[i] < 1e7f)) return false;
    out = p.m;
    return true;
}

// ---- shared quest items ----
#pragma pack(push, 1)
struct ItemMsg { char package[48] = {}; char itemClass[64] = {}; int32_t amount = 0; };
struct PktItem { PktHeader h; ItemMsg m; };
#pragma pack(pop)
inline PktItem EncodeItem(const ItemMsg& m) { PktItem p; p.h = { kMagic, kProto, PKT_ITEM }; p.m = m; return p; }
inline bool DecodeItem(const void* buf, uint32_t size, ItemMsg& out) {
    if (size != sizeof(PktItem)) return false;
    PktItem p; memcpy(&p, buf, sizeof(p));
    if (p.h.magic != kMagic || p.h.proto != kProto || p.h.type != PKT_ITEM) return false;
    p.m.package[47] = 0; p.m.itemClass[63] = 0;
    if (!IdentSafe(p.m.package, 47) || !IdentSafe(p.m.itemClass, 63) || p.m.amount <= 0 || p.m.amount > 999) return false;
    out = p.m;
    return true;
}
