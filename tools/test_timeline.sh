#!/bin/bash
# Dev test: start the game, send console commands ($1), then take a screenshot every $2 seconds for $3 seconds
# into $4 (folder), then close the game.
CMDS="$1"; EVERY="${2:-10}"; TOTAL="${3:-120}"; OUT="$4"
DIR="/d/Steam/steamapps/common/BioShock Remastered/Build/Final/coop"; LOG="$DIR/coop.log"
if tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME ALREADY RUNNING"; exit 2; fi
rm -f "$LOG" "$DIR/dev_commands.txt"; mkdir -p "$OUT"
cmd //c start "" "steam://rungameid/409710"
for ((i=0; i<120; i++)); do sleep 1; [ -f "$LOG" ] && grep -q "ProcessEvent hooked" "$LOG" && break; done
sleep 4; printf '%s\n' "$CMDS" | tr ';' '\n' > "$DIR/dev_commands.txt"; echo "sent commands"
for ((t=0; t<TOTAL; t+=EVERY)); do
  sleep "$EVERY"
  tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd || { echo "GAME EXITED at ${t}s"; break; }
  powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/screenshot.ps1" "$OUT/t$(printf %03d $((t+EVERY))).png" >/dev/null
done
grep -v "DirectInput device (other)\|game created a DirectInput" "$LOG"
taskkill //IM BioshockHD.exe //F >/dev/null 2>&1 && echo "(game closed)"
