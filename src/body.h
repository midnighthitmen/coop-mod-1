#pragma once
// Player bodies (our own model on the stand-in's animated skeleton). Game-thread side.
#include "ghost.h"
#include "render.h"
void BodyAfterProcessEvent(void* obj, void* func, void* parms);   // after every engine->script call (reads the camera)
void BodyTick();
void BodySetGhosts(const std::vector<void*>& actors);   // world tick: the stand-in actors of the other players
bool BodyCamera(RCamera& out);   // the camera of the latest frame (false before the first one)                                                   // once per world tick: bones of every body -> renderer
void BodyDevCamProbe();   // dev: log the game's camera and the distance to the wall straight ahead
void BodyDevTest();       // dev: toggle a stick figure on the test ghost's bones (!ghost first)
