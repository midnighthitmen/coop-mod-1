#!/bin/bash
# Dev test: start BioShock through Steam, wait for a log line matching $1 (regex), print the log, close the game.
# Usage: tools/test_run.sh "Engine: [0-9]+ objects|Engine: not found|self-check failed" [timeout_s]
PATTERN="${1:-Engine: [0-9]+ objects|Engine: not found|self-check failed}"
TIMEOUT="${2:-150}"
LOG="/d/Steam/steamapps/common/BioShock Remastered/Build/Final/coop/coop.log"
if tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME ALREADY RUNNING - not starting another"; exit 2; fi
rm -f "$LOG"
cmd //c start "" "steam://rungameid/409710"
for ((i=0; i<TIMEOUT; i++)); do
  sleep 1
  if [ -f "$LOG" ] && grep -Eq "$PATTERN" "$LOG"; then echo "MATCHED after ${i}s"; break; fi
  if [ $i -gt 30 ] && ! tasklist //FI "IMAGENAME eq BioshockHD.exe" | grep -qi bioshockhd; then echo "GAME EXITED/CRASHED after ${i}s"; break; fi
done
[ $i -ge $TIMEOUT ] && echo "TIMEOUT after ${TIMEOUT}s"
sleep 2
cat "$LOG" 2>/dev/null | grep -v "DirectInput device (other)"
taskkill //IM BioshockHD.exe //F >/dev/null 2>&1 && echo "(game closed)"
