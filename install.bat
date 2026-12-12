@echo off
rem Copies the co-op add-on next to BioshockHD.exe. Changes no game files.
set GAME=%~dp0..\Build\Final
if not exist "%GAME%\BioshockHD.exe" ( echo Could not find BioshockHD.exe in "%GAME%" & pause & exit /b 1 )
copy /y "%~dp0build\dinput8.dll" "%GAME%\dinput8.dll" >nul || ( echo Copy failed - is the game still running? & pause & exit /b 1 )
echo Installed. Start BioShock Remastered from Steam.
pause
