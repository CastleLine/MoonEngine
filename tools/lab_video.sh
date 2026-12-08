#!/usr/bin/env bash
# Record one lab run to an MP4 (Xvfb + x11grab). Test bench only.
set -u
COURSE="${COURSE:-highspeedring}"
CAR="${CAR:-ka_01}"
DUR="${DUR:-40}"
OUT="${OUT:-/tmp/lab-run.mp4}"
DISC="${LAB_DISC:-/mnt/ssd/gt4/Gran Turismo 4 (USA) (v2.00).iso}"
SRC_PREF="$HOME/.local/share/MoonEngine/MoonEngine"
WORK="/tmp/engvid-$$"
mkdir -p "$WORK/MoonEngine/MoonEngine"
cp "$SRC_PREF/options.ini" "$WORK/MoonEngine/MoonEngine/" 2>/dev/null || true
cp "$SRC_PREF/video.ini" "$WORK/MoonEngine/MoonEngine/" 2>/dev/null || true
CONFIG="$WORK/MoonEngine/MoonEngine/options.ini"

N=150
while [ -e "/tmp/.X11-unix/X$N" ]; do N=$((N+1)); done
Xvfb ":$N" -screen 0 1280x720x24 >"$WORK/xvfb.log" 2>&1 &
XPID=$!
sleep 0.5
env DISPLAY=":$N" XDG_DATA_HOME="$WORK" SDL_AUDIODRIVER=dummy \
    MOON_ENGINE_ACCEL_TRACE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=5 MOON_LAB_FULL_THROTTLE=1 \
    ./build-linux/MoonEngine "$DISC" --renderer vulkan --config-file "$CONFIG" \
    --window 1280x720 --drive --race-course "$COURSE" --race-car "$CAR" "$@" \
    >"$WORK/run.log" 2>&1 &
GPID=$!
# wait until the car is actually on track before recording (Vulkan init can take 20-40 s)
for _ in $(seq 1 90); do
    grep -aq "eng run:" "$WORK/run.log" && break
    sleep 1
done
# record only once the car is actually up to speed: the field is capped around
# 50 km/h during the rolling start, so a fixed delay captures the parade lap
for _ in $(seq 1 120); do
    kmh=$(grep -aoE "kmh=[0-9.]+" "$WORK/run.log" | tail -1 | cut -d= -f2)
    [ -n "${kmh:-}" ] || kmh=0
    awk -v k="$kmh" "BEGIN{exit !(k >= ${REC_AT:-70})}" && break
    sleep 0.5
done
sleep "${REC_START:-2}"
ffmpeg -loglevel error -y -f x11grab -video_size 1280x720 -framerate 20 -i ":$N.0" \
    -t "$DUR" -c:v libx264 -preset veryfast -crf 26 -pix_fmt yuv420p "$OUT" >/dev/null 2>&1
kill "$GPID" 2>/dev/null || true
wait "$GPID" 2>/dev/null || true
kill "$XPID" 2>/dev/null || true
wait "$XPID" 2>/dev/null || true
echo "video=$OUT"
grep -aoE "kmh=[0-9.]+" "$WORK/run.log" | cut -d= -f2 | sort -n | tail -1 | sed 's/^/max_kmh=/'
ls -lh "$OUT" | awk '{print "size="$5}'
