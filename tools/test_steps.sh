#!/bin/bash
# Dev test: start the game; each argument is one step: "wait:REGEX" waits for a log line, "sleep:N" waits N seconds,
# "shot:NAME" takes a screenshot into $SHOTS ("crop:NAME@x,y,w,h" a full-size cut-out), anything else is written to dev_commands.txt (';' separates lines).
# The game is closed at the end. Example: tools/test_steps.sh "open 1-Medical" "wait:player has control" "sleep:3" "!ghost"
DIR="/d/Steam/steamapps/common/BioShock Remastered/Build/Final/coop"; LOG="$DIR/coop.log"
SHOTS="${SHOTS:-/c/Users/xPSSx/AppData/Local/Temp/claude/s/423513805898/scratchpad/shots}"
if tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME ALREADY RUNNING"; exit 2; fi
rm -f "$LOG" "$DIR/dev_commands.txt"; mkdir -p "$SHOTS"
cmd //c start "" "steam://rungameid/409710"
for ((i=0; i<120; i++)); do sleep 1; [ -f "$LOG" ] && grep -q "ProcessEvent hooked" "$LOG" && break; done
sleep 4
for step in "$@"; do
  tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd || { echo "GAME EXITED before: $step"; break; }
  case "$step" in
    wait:*) re="${step#wait:}"; for ((i=0; i<150; i++)); do grep -Eq "$re" "$LOG" && break; sleep 1; done; echo "waited ${i}s for $re";;
    sleep:*) sleep "${step#sleep:}";;
    crop:*) a="${step#crop:}"; powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/screenshot.ps1" "$SHOTS/${a%%@*}.png" "${a#*@}" >/dev/null;;
    shot:*) powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/screenshot.ps1" "$SHOTS/${step#shot:}.png" >/dev/null;;
    *) while [ -f "$DIR/dev_commands.txt" ]; do sleep 0.3; done; printf '%s\n' "$step" | tr ';' '\n' > "$DIR/dev_commands.txt"; sleep 1;;
  esac
done
sleep 1
grep -v "DirectInput device (other)\|game created a DirectInput" "$LOG"
taskkill //IM BioshockHD.exe //F >/dev/null 2>&1 && echo "(game closed)"
