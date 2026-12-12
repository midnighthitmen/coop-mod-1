#pragma once
// "Ghosts": the stand-in bodies that show the other players in your world. Game thread only.
#include <string>

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Rot3 { int pitch = 0, yaw = 0, roll = 0; };   // Unreal rotation units: 65536 = full turn

bool LocalPawnTransform(Vec3& loc, Rot3& rot);       // where this PC's player is (false if no player in the world)
void* GhostSpawn(const Vec3& loc, const Rot3& rot);  // returns the actor, or null
void GhostMove(void* ghost, const Vec3& loc, const Rot3& rot);
void GhostDestroy(void* ghost);
std::string GhostDevSpawnTest();                     // dev: spawn one in front of the player, report what happened
