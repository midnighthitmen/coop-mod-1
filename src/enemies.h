#pragma once
// Enemy sync: the host's game owns the enemies, other players' games keep copies in step. Game thread only.
#include <string>

void EnemiesTick(void* pc, const std::string& level);                 // from WorldTick
bool EnemiesOnProcessEvent(void* obj, void* func, void* parms);       // from the ProcessEvent hook; true = don't run it

// dev
void EnemiesDevList(const char* tag);
void EnemiesDevRecord(bool on);   // act as host and record what it would send -> coop\enemy_rec.bin
void EnemiesDevPlay();            // act as client fed by that recording
void EnemiesDevHurt(float amount);// hurt the nearest enemy as if my player did it
void EnemiesDevFakePlayer();          // a pretend player (slot 1) next to the nearest splicer; again = off
void EnemiesDevShowDummies(bool on);  // make the invisible stand-in targets visible (testing)
void EnemiesDevWatch();
