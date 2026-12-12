#include <windows.h>
#include <cstdio>
#include <cstdarg>
#include "log.h"

static wchar_t g_folder[MAX_PATH];
static CRITICAL_SECTION g_cs;
static FILE* g_file = nullptr;

extern HMODULE g_self;

const wchar_t* ModFolder() { return g_folder; }

void LogInit() {
    InitializeCriticalSection(&g_cs);
    GetModuleFileNameW(g_self, g_folder, MAX_PATH);
    wchar_t* slash = wcsrchr(g_folder, L'\\');
    if (slash) slash[1] = 0;
    wcscat_s(g_folder, L"coop\\");
    CreateDirectoryW(g_folder, nullptr);
    wchar_t path[MAX_PATH];
    swprintf_s(path, L"%scoop.log", g_folder);
    g_file = _wfopen(path, L"w");
}

void Log(const char* fmt, ...) {
    if (!g_file) return;
    EnterCriticalSection(&g_cs);
    SYSTEMTIME t; GetLocalTime(&t);
    fprintf(g_file, "[%02d:%02d:%02d.%03d] ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    va_list a; va_start(a, fmt); vfprintf(g_file, fmt, a); va_end(a);
    fputc('\n', g_file);
    fflush(g_file);
    LeaveCriticalSection(&g_cs);
}
