@echo off
rem Builds build\jackview.exe: draws our player model offline with the mod's own loader and shader, and checks the
rem mod's bone maths against tools/jack2/rig.py. Run from any folder.
setlocal
set ROOT=%~dp0..\..\
set VCVARS=D:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars32.bat
if not exist "%VCVARS%" (
  for /f "usebackq delims=" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -property installationPath`) do set VCVARS=%%i\VC\Auxiliary\Build\vcvars32.bat
)
call "%VCVARS%" >nul || exit /b 1
if not exist "%ROOT%build\view" mkdir "%ROOT%build\view"
pushd "%ROOT%build\view"
rem our player model's shader, compiled now and kept in the program (nothing is compiled while the game runs)
fxc /nologo /T vs_4_0 /E vs /O3 /Vn g_jackVs /Fh jack_vs.h "%ROOT%src\jack.hlsl" >nul || goto :fail
fxc /nologo /T ps_4_0 /E ps /O3 /Vn g_jackPs /Fh jack_ps.h "%ROOT%src\jack.hlsl" >nul || goto :fail
cl /nologo /O2 /MT /EHsc /std:c++17 /W3 /DNDEBUG /DWIN32_LEAN_AND_MEAN /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS ^
   /I"%ROOT%src" /I"%ROOT%build\view" "%ROOT%tools\jackview\jackview.cpp" "%ROOT%src\jackdraw.cpp" ^
   /Fe"%ROOT%build\jackview.exe" d3d11.lib d3dcompiler.lib dxgi.lib || goto :fail
popd
echo BUILD OK: %ROOT%build\jackview.exe
exit /b 0
:fail
popd
echo BUILD FAILED
exit /b 1
