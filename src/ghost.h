#pragma once
// "Ghosts": the stand-in bodies that show the other players in your world. Game thread only.
#include <string>
#include <vector>

struct Vec3 { float x = 0, y = 0, z = 0; };
struct Rot3 { int pitch = 0, yaw = 0, roll = 0; };   // Unreal rotation units: 65536 = full turn

bool LocalPawnTransform(Vec3& loc, Rot3& rot);       // where this PC's player is (false if no player in the world)
void* GhostSpawn(const Vec3& loc, const Rot3& rot);  // returns the actor, or null
void GhostMove(void* ghost, const Vec3& loc, const Rot3& rot);
void GhostDestroy(void* ghost);
int GhostPlayAnim(void* ghost, const char* anim, bool loop, float easeIn = 0.25f);   // handle, or -1 if the model has no such animation
struct GhostAnims { int idle = -1; int walk[4] = { -1, -1, -1, -1 }; int run[4] = { -1, -1, -1, -1 }; };   // name indexes; [fwd, back, left, right]
GhostAnims GhostResolveAnims(void* ghost);
int GhostPlayAnimIdx(void* ghost, int nameIdx, bool loop, float easeIn, int channel = 0);
void GhostHoldAnim(void* ghost, int handle, float time);   // jump to a time and stay there
void GhostStopAnim(void* ghost, int handle);             // fade it out   // handle, or -1
void GhostSetAnimRate(void* ghost, int handle, float rate);
float GhostAnimLength(void* ghost, int nameIdx);   // seconds, 0 if unknown
bool GhostAnimValid(void* ghost, int nameIdx);
std::string GhostDevSpawnTest();
std::string GhostDevAnimTest(const char* anim);      // dev: play an animation on the last test ghost                     // dev: spawn one in front of the player, report what happened
void GhostDevSetClass(const char* pkg, const char* cls);
std::string GhostDevBones(const char* arg);         // dev: skeleton dump / hide / track

// Skeleton access (the bones of a stand-in model, animated by the game).
struct GhostBoneName { int index = 0, number = 0; };   // an FName
bool GhostSkeleton(void* ghost, std::vector<GhostBoneName>& names, std::vector<int>& parents);
bool GhostBoneCoords(void* ghost, const GhostBoneName& bone, float out[12], bool socket = false);   // origin, x, y, z axes in the world
void* GhostDevTestActor();   // the "!ghost" test ghost, if it still exists
void GhostDevAnimList(void* ghost);   // dev: playable animations -> coop\\anims.txt
