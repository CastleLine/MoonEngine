#!/bin/bash
# Caine's own playtest: a long real race, screenshots along the way.
set -u
DISP=${DISP:-:98}
OUT=${OUT:-/tmp/playtest}
mkdir -p "$OUT"
rm -f "$OUT"/*.png "$OUT"/game.err
if ! xdpyinfo -display "$DISP" >/dev/null 2>&1; then
    Xvfb "$DISP" -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
    sleep 2
fi
mkdir -p /tmp/mtest/MoonEngine
[ -f /tmp/mtest/MoonEngine/MoonEngine/options.ini ] ||
    cp -r /home/or/.local/share/MoonEngine/MoonEngine /tmp/mtest/MoonEngine/ 2>/dev/null

XDG_DATA_HOME=/tmp/mtest DISPLAY="$DISP" MOON_PHANTOM_POS_TRACE=1 \
  /home/or/moonengine/build-linux/MoonEngine /mnt/ssd/gt4/gt4.iso \
  --drive --race-course grandvalley_east --race-car s500_63 --window 1280x720 \
  > "$OUT/game.out" 2> "$OUT/game.err" &
PID=$!
for t in 25 45 65 85 105 125; do
    sleep 20
    DISPLAY="$DISP" import -window root "$OUT/shot_${t}.png" 2>/dev/null
done
kill $PID 2>/dev/null
wait $PID 2>/dev/null
echo "shots:"; ls "$OUT"/*.png | wc -l
echo "frames reached:"; grep -o "pos table: f=[0-9]*" "$OUT/game.err" | tail -1
echo "phantom errors:"; grep -iE "phantom.*(bad|refus|missing|crawl|fail)" "$OUT/game.err" | head -5
