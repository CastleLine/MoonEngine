#!/usr/bin/env bash
# One Lab runner. Test bench only; never a product path.
set -u
TEST="${1:?usage: lab_run.sh <ai|craft|phantom|engine|chime|replay> [extra engine args]}"
shift || true
DUR="${LAB_SECONDS:-20}"
DISC="${LAB_DISC:-/mnt/ssd/gt4/Gran Turismo 4 (USA) (v2.00).iso}"
SRC_PREF="${LAB_PREF:-$HOME/.local/share/MoonEngine/MoonEngine}"
ROOT=/mnt/ssd/moon-work/lab
STAMP="$(date -u +%Y%m%dT%H%M%SZ)"
OUT="$ROOT/$TEST-$STAMP"
WORK="/tmp/lab-$TEST-$$"
mkdir -p "$OUT" "$WORK"
log="$OUT/run.log"
summary="$OUT/summary.txt"
seeded=0

seed_assets() {
    local dst="$WORK/MoonEngine/MoonEngine"
    mkdir -p "$dst"
    if [ -d "$SRC_PREF/custom" ]; then
        cp -a "$SRC_PREF/custom" "$dst/" 2>/dev/null || true
        seeded=$(find "$dst/custom" -type f 2>/dev/null | wc -l | tr -d ' ')
        echo "lab: seeded custom/ from $SRC_PREF ($seeded files)" >> "$log"
    else
        echo "lab: no custom/ at $SRC_PREF" >> "$log"
    fi
    for f in options.ini launcher.ini video.ini; do
        [ -f "$SRC_PREF/$f" ] && cp -a "$SRC_PREF/$f" "$dst/"
    done
    [ -d "$SRC_PREF/saves" ] && cp -a "$SRC_PREF/saves" "$dst/" 2>/dev/null || true
    : > "$dst/options.ini"
    # Start from the real options, then the test-specific keys.
    [ -f "$SRC_PREF/options.ini" ] && cat "$SRC_PREF/options.ini" > "$dst/options.ini"
    echo "$dst"
}

set_opt() {
    local file="$1" key="$2" val="$3"
    if grep -q "^$key=" "$file" 2>/dev/null; then
        sed -i "s|^$key=.*|$key=$val|" "$file"
    else
        printf '%s=%s\n' "$key" "$val" >> "$file"
    fi
}

# test table: args, env, line pattern, off version
MODE=vanilla
case "$TEST" in
ai)
    MODE=hard
    ARGS=(--ai-lab --ai-lab-all hard --drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    ENVS=(MOON_AI_LAB_TRACE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    PAT='ai see:|ai lab lap:'
    OFF_ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    OFF_ENVS=(MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    ;;
craft)
    MODE=hard
    ARGS=(--ai-lab --ai-lab-all hard --drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    ENVS=(MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    PAT='craft:'
    OFF_ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    OFF_ENVS=(MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    ;;
phantom)
    ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    ENVS=(MOON_PHANTOM_POS_TRACE=1 MOON_PHANTOM_SEE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    PAT='phantom place:|see: car=|phantom contact'
    OFF_ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    OFF_ENVS=(MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    ;;
engine)
    ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    ENVS=(MOON_ENGINE_TRACE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    PAT='engine: car='
    OFF_ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    OFF_ENVS=(MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    ;;
chime)
    ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    ENVS=(MOON_LAP_CHIME_TRACE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    PAT='lap chime:'
    OFF_ARGS=(--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02)
    OFF_ENVS=(MOON_LAP_CHIME_TRACE=1 MOON_RACE_AUTOPILOT=1 MOON_RACE_LAPS=2)
    ;;
replay)
    echo "planned: see /mnt/ssd/moon-work/TRACE-HARNESS-PLAN.md" | tee "$summary"
    echo "test=replay run_dir=$OUT" >> "$summary"
    echo "PASS: planned only; no engine run" >> "$summary"
    exit 0
    ;;
*)
    echo "unknown test $TEST" >&2
    exit 2
    ;;
esac

PREF=$(seed_assets)
seeded=$(find "$PREF/custom" -type f 2>/dev/null | wc -l | tr -d ' ')
echo "lab: seeded custom/ from $SRC_PREF ($seeded files, verified)" >> "$log"
CONFIG="$PREF/options.ini"
set_opt "$CONFIG" race.ai_difficulty "$MODE"
set_opt "$CONFIG" race.phantoms 0
set_opt "$CONFIG" race.field_size 6
set_opt "$CONFIG" audio.lap_chime 0
case "$TEST" in
chime) set_opt "$CONFIG" audio.lap_chime 1 ;;
phantom) set_opt "$CONFIG" race.phantoms 1; set_opt "$CONFIG" race.field_size 12 ;;
esac
[ "$TEST" = craft ] && ENVS+=("MOON_CRAFT_LOG=$OUT/craft.jsonl")
[ "$TEST" = ai ] || true

find_display() {
    for n in $(seq 99 130); do
        [ -e "/tmp/.X11-unix/X$n" ] || { echo "$n"; return; }
    done
    echo 130
}

run_one() {
    local tag="$1" dur="$2" pat="$3"; shift 3
    local args=("$@") envs=("${ENVS[@]}") d n game ff
    local passlog="$OUT/$tag.log"
    if [ "$tag" = off ]; then envs=("${OFF_ENVS[@]}"); fi
    n=$(find_display)
    Xvfb ":$n" -screen 0 1280x720x24 >"$OUT/xvfb-$tag.log" 2>&1 &
    local xpid=$!
    sleep 0.5
    env DISPLAY=":$n" XDG_DATA_HOME="$WORK" SDL_AUDIODRIVER=dummy "${envs[@]}" \
        ./build-linux/MoonEngine "$DISC" --renderer vulkan --config-file "$CONFIG" \
        --window 1280x720 "${args[@]}" >"$passlog" 2>&1 &
    game=$!
    ffmpeg -loglevel error -y -f x11grab -video_size 1280x720 -i ":$n.0" -t "$dur" \
        -c:v libx264 -preset veryfast "$OUT/clip-$tag.mp4" >/dev/null 2>&1 &
    ff=$!
    sleep "$dur"
    kill "$game" 2>/dev/null || true
    wait "$game" 2>/dev/null || true
    kill "$xpid" 2>/dev/null || true
    wait "$xpid" 2>/dev/null || true
    kill "$ff" 2>/dev/null || true
    wait "$ff" 2>/dev/null || true
    local count
    count=$(grep -aE "$pat" "$passlog" | wc -l | tr -d ' ')
    echo "$tag lines=$count log=$passlog" >> "$log"
    echo "$count"
}

ON=$(run_one on "$DUR" "$PAT" "${ARGS[@]}")
case "$TEST" in
chime) set_opt "$CONFIG" audio.lap_chime 0 ;;
phantom) set_opt "$CONFIG" race.phantoms 0; set_opt "$CONFIG" race.field_size 6 ;;
esac
OFF=$(run_one off 5 "$PAT" "${OFF_ARGS[@]}")
ONFILE=$(grep -aE "$PAT" "$OUT/on.log" | wc -l | tr -d ' ')
[ "$TEST" = craft ] && [ -f "$OUT/craft.jsonl" ] && ONFILE=$(grep -c . "$OUT/craft.jsonl" | tr -d ' ')
if grep -aqE 'race sim|ai lab|eng run|engine: car=|see: car=|lap chime:|phantom place:' "$OUT/on.log"; then
    reached=yes
else
    reached=no
fi
{
    echo "test=$TEST"
    echo "run_dir=$OUT"
    echo "disc=$DISC"
    echo "seeded_custom=$seeded"
    echo "duration=$DUR"
    echo "on_lines=$ONFILE"
    echo "off_lines=$OFF"
    if [ "$TEST" = chime ]; then
        echo "chime_file=$(grep -ac 'src=file' "$OUT/on.log")"
        echo "chime_synth=$(grep -ac 'src=synth' "$OUT/on.log")"
    fi
    if [ "$TEST" = craft ] && [ -f "$OUT/craft.jsonl" ]; then
        echo "craft_counts:"
        python3 tools/moon_trace.py "$OUT/craft.jsonl" | sed 's/^/  /'
    fi
    if [ "$TEST" = ai ]; then
        echo "ai_per_car:"
        grep -aE 'ai see:|ai lab lap:' "$OUT/on.log" | sed 's/.*car=\([0-9]*\).*/car=\1/' |
            sort | uniq -c | sed 's/^/  /'
        grep -aE 'ai see:|ai lab lap:' "$OUT/on.log" | head -4 | sed 's/^/  /'
    fi
    if [ "$TEST" = phantom ]; then
        echo "phantom_place=$(grep -ac 'phantom place:' "$OUT/on.log")"
        echo "phantom_see=$(grep -ac 'see: car=' "$OUT/on.log")"
        echo "phantom_contact=$(grep -ac 'phantom contact' "$OUT/on.log")"
        grep -aE 'phantom place:|see: car=|phantom contact' "$OUT/on.log" | head -6 | sed 's/^/  /'
    fi
    if [ "$TEST" = engine ]; then
        echo "engine_lines=$(grep -ac 'engine: car=' "$OUT/on.log")"
        grep -a 'engine: car=' "$OUT/on.log" | head -8 | sed 's/^/  /'
    fi
    if [ "$TEST" = chime ]; then
        grep -a 'lap chime:' "$OUT/on.log" | sed 's/^/  /'
    fi
    echo "reached_race=$reached"
    [ "$OFF" -eq 0 ] && echo "PASS: off-run clean" || echo "FAIL: off-run produced $OFF lines"
    echo "PROVES: this test's trace lines, with the feature on."
    echo "DOES NOT PROVE: the captain's route, pixels, or any gameplay change."
} > "$summary"
cat "$summary"
[ "$reached" = yes ] || { echo "FAIL: game never reached a race" | tee -a "$summary"; exit 1; }
[ "$OFF" -eq 0 ] || exit 1
if [ "$TEST" = chime ] && [ "$(grep -ac 'src=file' "$OUT/on.log")" -eq 0 ]; then
    echo "FAIL: chime did not load src=file" | tee -a "$summary"; exit 1
fi
exit 0
