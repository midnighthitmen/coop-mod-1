@echo off
rem Copies the co-op add-on next to BioshockHD.exe. Changes no game files.
set GAME=%~dp0..\Build\Final
if not exist "%GAME%\BioshockHD.exe" ( echo Could not find BioshockHD.exe in "%GAME%" & pause & exit /b 1 )
copy /y "%~dp0build\dinput8.dll" "%GAME%\dinput8.dll" >nul || ( echo Copy failed - is the game still running? & pause & exit /b 1 )
if not exist "%GAME%\coop" mkdir "%GAME%\coop"
rem the player model (our own Jack: model + textures). The first Jack's single file is no longer used.
if not exist "%GAME%\coop\jack" mkdir "%GAME%\coop\jack"
copy /y "%~dp0assets\jack\*.*" "%GAME%\coop\jack\" >nul || ( echo Could not copy the player model & pause & exit /b 1 )
del /q "%GAME%\coop\jack.jbm" 2>nul
echo Installed. Start BioShock Remastered from Steam.
pause
