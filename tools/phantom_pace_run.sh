#!/bin/bash
# Run one phantom race on a throwaway X display and hand the log to pace_check.py.
# Caine's independent gate: it does not trust anything Sanji says.
set -u
LOG=${1:-/tmp/phantom-pace-$(date +%H%M%S).log}
COURSE=${2:-grandvalley_east}
CAR=${3:-s500_63}
ENGINE=${ENGINE:-/home/or/moonengine/build-linux/MoonEngine}
ISO=${ISO:-/mnt/ssd/gt4/gt4.iso}
DISP=${DISP:-:99}

if ! xdpyinfo -display "$DISP" >/dev/null 2>&1; then
    Xvfb "$DISP" -screen 0 1280x720x24 -nolisten tcp >/dev/null 2>&1 &
    sleep 2
fi

mkdir -p /tmp/mtest/MoonEngine
[ -f /tmp/mtest/MoonEngine/MoonEngine/options.ini ] ||
    cp -r /home/or/.local/share/MoonEngine/MoonEngine /tmp/mtest/MoonEngine/ 2>/dev/null

XDG_DATA_HOME=/tmp/mtest DISPLAY="$DISP" MOON_PHANTOM_POS_TRACE=1 \
    timeout 75 "$ENGINE" "$ISO" --drive --race-course "$COURSE" --race-car "$CAR" \
    --window 1280x720 > "${LOG%.log}.out" 2> "$LOG"
echo "log: $LOG"
python3 /home/or/moonengine/tools/pace_check.py "$LOG"
