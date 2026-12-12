#pragma once
#include <windows.h>
// While the co-op menu is open the game doesn't see the mouse/keyboard; the menu gets them instead.
// The game reads input through DirectInput (we are its dinput8.dll), so we filter that, and the window messages.

bool MenuOpen();
void SetMenuOpen(bool open);
void InputHookDirectInput(void* directInput8);  // called by the dinput8 proxy when the game creates DirectInput
void InputInstallWndProc(HWND hwnd);
void InputFeedImGui();                          // between ImGui_ImplWin32_NewFrame() and ImGui::NewFrame()
void InputDevHold(int what, unsigned long ms);   // dev: 0 = left mouse, 1 = R key
