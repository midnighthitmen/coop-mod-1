@echo off
rem Removes the co-op add-on. The game is back to normal afterwards.
set GAME=%~dp0..\Build\Final
del /q "%GAME%\dinput8.dll" 2>nul
rmdir /s /q "%GAME%\coop" 2>nul
echo Removed. BioShock is back to normal.
pause
