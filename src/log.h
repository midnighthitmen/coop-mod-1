#pragma once
// Tiny log file: <game folder>\Build\Final\coop\coop.log
// Never logs personal data beyond what the player sees on screen.

void LogInit();
void Log(const char* fmt, ...);
const wchar_t* ModFolder(); // ...\Build\Final\coop\  (with trailing backslash)
