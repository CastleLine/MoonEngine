#!/bin/bash
# One-command verification for the phantom field: race -> pace gate -> lap gate.
# Caine's own bar before the captain is asked to playtest.
#
#   tools/phantom_verify.sh [course] [laps] [car]
#   e.g. tools/phantom_verify.sh tsukuba 3 s500_63
#
# Exits 0 only when every gate passes.
set -u
COURSE=${1:-tsukuba}
LAPS=${2:-3}
CAR=${3:-s500_63}
DISP=${DISP:-:98}
SECS=${SECS:-280}
LOG=${LOG:-/tmp/verify-$COURSE.log}
ENGINE=${ENGINE:-/home/or/moonengine/build-linux/MoonEngine}
ISO=${ISO:-/mnt/ssd/gt4/gt4.iso}

if ! xdpyinfo -display "$DISP" >/dev/null 2>&1; then
    Xvfb "$DISP" -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
    sleep 2
fi
mkdir -p /tmp/mtest/MoonEngine
[ -f /tmp/mtest/MoonEngine/MoonEngine/options.ini ] ||
    cp -r /home/or/.local/share/MoonEngine/MoonEngine /tmp/mtest/MoonEngine/ 2>/dev/null

echo "== race: $COURSE, $LAPS laps, player $CAR, ${SECS}s"
XDG_DATA_HOME=/tmp/mtest DISPLAY="$DISP" MOON_PHANTOM_POS_TRACE=1 \
    timeout "$SECS" "$ENGINE" "$ISO" --drive --race-course "$COURSE" --race-car "$CAR" \
    --window 1280x720 > "${LOG%.log}.out" 2> "$LOG"
echo "   log: $LOG ($(grep -c 'pos table' "$LOG") samples)"

rc=0
echo
echo "== pace gate"
python3 /home/or/moonengine/tools/pace_check.py "$LOG" || rc=1
echo
echo "== lap/finish gate"
python3 /home/or/moonengine/tools/lap_check.py "$LOG" --laps "$LAPS" || rc=1
echo
echo "== engine self-test"
/home/or/moonengine/build-linux/phantom_pace_tests "$ISO" 2>&1 | tail -3 || rc=1

echo
if [ $rc -eq 0 ]; then
    echo "RESULT: ALL GATES PASS"
else
    echo "RESULT: FAIL - do not hand this to the captain"
fi
exit $rc
