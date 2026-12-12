#!/bin/bash
# Dev test: start the game, wait for the engine + script hook, send console command(s) ($1, default CONTINUEGAME),
# then wait for a log line matching $2, print the log, close the game.
CMDS="${1:-CONTINUEGAME}"
PATTERN="${2:-pawn ShockPlayer}"
TIMEOUT="${3:-150}"
AFTER="${4:-}"          # commands to send once the pattern matched (e.g. "!dumpworld")
WAIT_AFTER="${5:-6}"
DIR="/d/Steam/steamapps/common/BioShock Remastered/Build/Final/coop"
LOG="$DIR/coop.log"
if tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME ALREADY RUNNING - not starting another"; exit 2; fi
rm -f "$LOG" "$DIR/dev_commands.txt"
cmd //c start "" "steam://rungameid/409710"
sent=0
for ((i=0; i<TIMEOUT; i++)); do
  sleep 1
  [ -f "$LOG" ] || continue
  if [ $sent -eq 0 ] && grep -q "ProcessEvent hooked" "$LOG"; then sleep 4; printf '%s\n' "$CMDS" | tr ';' '\n' > "$DIR/dev_commands.txt"; sent=1; echo "sent commands at ${i}s"; fi
  if grep -Eq "$PATTERN" "$LOG"; then echo "MATCHED after ${i}s"; sleep 4; if [ -n "$AFTER" ]; then printf '%s\n' "$AFTER" | tr ';' '\n' > "$DIR/dev_commands.txt"; sleep "$WAIT_AFTER"; fi; break; fi
  if grep -Eq "not found|self-check failed|not its type|crashed" "$LOG"; then echo "ERROR LINE after ${i}s"; break; fi
  if [ $i -gt 30 ] && ! tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME EXITED/CRASHED after ${i}s"; break; fi
done
[ $i -ge $TIMEOUT ] && echo "TIMEOUT after ${TIMEOUT}s"
grep -v "DirectInput device (other)\|game created a DirectInput" "$LOG"
[ -n "$SHOT" ] && powershell -NoProfile -ExecutionPolicy Bypass -File "$(dirname "$0")/screenshot.ps1" "$SHOT"
taskkill //IM BioshockHD.exe //F >/dev/null 2>&1 && echo "(game closed)"
