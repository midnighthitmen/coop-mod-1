@echo off
rem Builds build\dinput8.dll (32-bit, like the game). Run from any folder.
setlocal
set ROOT=%~dp0
set VCVARS=D:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat
if not exist "%VCVARS%" (
  for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VCVARS=%%i\VC\Auxiliary\Build\vcvars32.bat
)
call "%VCVARS%" >nul || exit /b 1
if not exist "%ROOT%build\obj" mkdir "%ROOT%build\obj"
pushd "%ROOT%build\obj"
rem our player model's shader, compiled now and kept in the program (nothing is compiled while the game runs)
fxc /nologo /T vs_4_0 /E vs /O3 /Vn g_jackVs /Fh jack_vs.h "%ROOT%src\jack.hlsl" >nul || goto :fail
fxc /nologo /T ps_4_0 /E ps /O3 /Vn g_jackPs /Fh jack_ps.h "%ROOT%src\jack.hlsl" >nul || goto :fail

set IMGUI=%ROOT%third_party\imgui
set MH=%ROOT%third_party\minhook
cl /nologo /c /O2 /MT /EHsc /std:c++17 /W3 /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
   /I"%ROOT%src" /I"%ROOT%build\obj" /I"%IMGUI%" /I"%MH%\include" ^
   "%ROOT%src\*.cpp" ^
   "%IMGUI%\imgui.cpp" "%IMGUI%\imgui_draw.cpp" "%IMGUI%\imgui_tables.cpp" "%IMGUI%\imgui_widgets.cpp" ^
   "%IMGUI%\backends\imgui_impl_win32.cpp" "%IMGUI%\backends\imgui_impl_dx11.cpp" || goto :fail
cl /nologo /c /O2 /MT /W3 /DNDEBUG /I"%MH%\include" ^
   "%MH%\src\buffer.c" "%MH%\src\hook.c" "%MH%\src\trampoline.c" "%MH%\src\hde\hde32.c" || goto :fail
link /nologo /DLL /OUT:"%ROOT%build\dinput8.dll" /DEF:"%ROOT%src\dinput8.def" /MACHINE:X86 ^
   *.obj d3d11.lib dxgi.lib shell32.lib ole32.lib dxguid.lib user32.lib gdi32.lib || goto :fail
popd
echo BUILD OK: %ROOT%build\dinput8.dll
exit /b 0
:fail
popd
echo BUILD FAILED
exit /b 1
