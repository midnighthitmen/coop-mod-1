#pragma once
// Calling the game's own UnrealScript functions (UObject::ProcessEvent), always on the game's thread.
#include <functional>
#include <string>
#include <vector>
#include <cstring>

bool ScriptInstall();                               // hooks ProcessEvent (needs the engine scan done)
void RunOnGameThread(std::function<void()> task);   // queued; runs inside the game's next ProcessEvent call
void* ScriptFindFunction(void* cls, const char* name);
bool ScriptCall(void* obj, void* function, void* parms);   // game thread only
void* LocalPlayerController();                      // the PlayerController of this PC's player (game thread)
std::string ConsoleCommand(const std::wstring& cmd);// game thread only; runs a console command as the local player
void DevCommandsPoll();                             // dev testing: runs lines from coop\dev_commands.txt (then deletes it)

// Parameter block for a script function, filled by parameter name (offsets come from the function's own properties).
struct ScriptParams {
    void* function = nullptr;
    std::vector<unsigned char> data;
    explicit ScriptParams(void* fn);
    bool ok() const { return function && !data.empty(); }
    int offsetOf(const char* name) const;               // -1 if no such parameter
    template <class T> bool set(const char* name, const T& v) {
        int o = offsetOf(name); if (o < 0 || o + (int)sizeof(T) > (int)data.size()) return false;
        memcpy(&data[o], &v, sizeof(T)); return true;
    }
    template <class T> T get(const char* name) const {
        T v{}; int o = offsetOf(name); if (o >= 0 && o + (int)sizeof(T) <= (int)data.size()) memcpy(&v, &data[o], sizeof(T)); return v;
    }
};
int NameIndex(const char* name);   // index of an existing FName, -1 if the game has no such name

void ScriptPumpFromInput();   // input hook -> run queued game-thread work
