#pragma once
// MinHook must be initialised exactly once; the game thread (DirectInput) and our start thread may both need it.
bool HooksInit();
