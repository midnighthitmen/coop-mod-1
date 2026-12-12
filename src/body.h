#pragma once
// Player bodies (our own model on the stand-in's animated skeleton). Game-thread side.
#include "ghost.h"
#include "render.h"
void BodyAfterProcessEvent(void* obj, void* func, void* parms);   // after every engine->script call (reads the camera)
void BodyTick();
struct BodyGhost {
    void* actor = nullptr; std::string weapon;
    int pitch = 0;                                 // where they look up/down (Unreal units, + = up)
    uint8_t shots = 0, casts = 0; bool reloading = false;
};
void BodySetGhosts(const std::vector<BodyGhost>& ghosts);   // world tick: the other players' stand-ins + what they hold
void BodyHeldWeapon(void* pawn, char* out, int size);
void BodyLocalActions(void* pawn, uint8_t& shots, uint8_t& casts, uint8_t& action);   // this player firing / casting / reloading       // the weapon this player holds, e.g. "Pistol" ("" = none)
bool BodyCamera(RCamera& out);   // the camera of the latest frame (false before the first one)                                                   // once per world tick: bones of every body -> renderer
void BodyDevCamProbe();   // dev: log the game's camera and the distance to the wall straight ahead
void BodyDevTest();       // dev: toggle a stick figure on the test ghost's bones (!ghost first)
bool BodyOnProcessEvent(void* obj, void* func);   // before the game runs a function; true = skip it (saving)
void BodyDevAnimList();   // dev: !animlist
void BodyDevTrace(bool on);
void BodyDevTraceEvent(void* obj, void* func);
void BodyDevUpperAnim(const char* arg);   // dev: !upperanim idle|fire|reload|swing|cast NAME
float BodyStandInLift(void* standIn, void* myPawn);   // raise a stand-in by this so its feet are on the floor
