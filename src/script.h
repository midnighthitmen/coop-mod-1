#pragma once
// Calling the game's own UnrealScript functions (UObject::ProcessEvent), always on the game's thread.
#include <functional>
#include <string>

bool ScriptInstall();                               // hooks ProcessEvent (needs the engine scan done)
void RunOnGameThread(std::function<void()> task);   // queued; runs inside the game's next ProcessEvent call
void* ScriptFindFunction(void* cls, const char* name);
bool ScriptCall(void* obj, void* function, void* parms);   // game thread only
void* LocalPlayerController();                      // the PlayerController of this PC's player (game thread)
std::string ConsoleCommand(const std::wstring& cmd);// game thread only; runs a console command as the local player
void DevCommandsPoll();                             // dev testing: runs lines from coop\dev_commands.txt (then deletes it)
