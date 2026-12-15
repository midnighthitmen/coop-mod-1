#pragma once
// Game-thread side of co-op: read the local player, show the other players' stand-in bodies, gather players at
// level start. Called from inside the game's own ProcessEvent (so always on the game thread).
#include <string>
#include <vector>
#include "ghost.h"

void WorldTick();                       // called often; does its own timing

// Dev/testing
void WorldToggleEcho();                 // a fake "remote player" that copies you 1 s later, standing to your side
void WorldTestGather();
void WorldSetWalker(float speed, float startDeg = 0);
void WorldSetWalkerStand(float dist, float azDeg, float turnDeg);   // dev: a standing test player dist units away,
                                                                   // azDeg off my view; my view turns to him; he faces me + turnDeg
void WorldSetWalkerWeapon(const char* mesh);   // dev: e.g. "Pistol"   // dev: fake player walking a circle (start angle: 180 = facing me)
void WorldTestTravel(const char* url, bool asIfFromHost);       // a fake player circling you at this speed (0 = off)                 // act as a client that just got "gather here" from a host 6 m in front of you

// Snapshot for the overlay (name tags), safe to call from the overlay thread.
struct NameTag { std::string name; Vec3 head; bool sameLevel = true; };
struct CameraView { bool valid = false; Vec3 loc; float pitch = 0, yaw = 0; float fovDeg = 90; float hfov = 0; bool lock = true; float zoom = 1; };   // hfov > 0: use the game's real lens
void WorldGetTags(CameraView& cam, std::vector<NameTag>& tags);

bool WorldOnProcessEvent(void* obj, void* func, void* parms);   // every script call from the engine; true = don't run it
void WorldTestScript(const char* label);   // dev: act as if another player set off this level script
void WorldDevVolumes(const char* moveInto);   // dev
void WorldTestGive(const char* pkg, const char* cls, int amount);   // dev
void WorldDevItemClasses();   // dev
void WorldWalkerAction(const char* what, int arg);   // dev: !walkerdo fire|cast|reload|pitch N
