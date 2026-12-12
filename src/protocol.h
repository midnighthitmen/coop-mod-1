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
