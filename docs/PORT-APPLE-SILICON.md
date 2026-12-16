# Apple Silicon (macOS arm64) port — working log

Goal: MoonEngine builds, launches and races natively on Tofu (Mac mini M4, macOS 26.4, 24 GB), and
Tofu becomes the testing workspace (hardware GPU instead of software rendering on Cortex).
Separate build tree: `~/moonengine/build-mac` on Tofu. Nothing here changes the Linux / Windows /
Switch / Android builds.

## Machine

- Tofu: `ssh orgolan@10.100.102.50`, arm64, macOS 26.4, Apple CommandLineTools clang.
- Deps installed on Tofu via brew (2026-12-15): `cmake`, `ninja`, `molten-vk`, `vulkan-headers`; python
  `pycparser==3.0`.
- Brew is NOT on the non-login PATH: prefix every remote command with
  `export PATH=/opt/homebrew/bin:$PATH`.

## Steps so far

1. **Sync**: `rsync -a --delete --exclude build-linux --exclude build --exclude build-mac --exclude .git
   /home/or/moonengine/ orgolan@10.100.102.50:~/moonengine/`
2. **Configure**: `cmake -S . -B build-mac -G Ninja -DCMAKE_BUILD_TYPE=Release`
   - First run stopped at `cmake/ReplayMath.cmake:10` — needs `pycparser==3.0` (known fresh-configure
     requirement on every platform). Installed with
     `python3 -m pip install --user --break-system-packages pycparser==3.0`.
   - Second run: **configure OK** — SDL2 2.30.9 (FetchContent, static), MoltenVK/volk found, OpenGL.framework
     found, ffmpeg external. `CMAKE_EXIT=0`.
3. **First build** (`cmake --build build-mac --target MoonEngine -j8`): failed on ONE compile error:
   `src/app/discord_presence.c:484: use of undeclared identifier 'MSG_DONTWAIT'` (macOS has no MSG_DONTWAIT).
   - Fix: near `#include <fcntl.h>` in `discord_presence.c`:
     `#ifndef MSG_DONTWAIT / #define MSG_DONTWAIT 0 / #endif` — the socket is already set `O_NONBLOCK` at
     open (`dp_open`), so the flag is redundant.
4. **Second build**: all objects compiled; link failed with
   `ld: unknown options: --start-group --end-group` — Apple ld64 has no GNU rescan groups.
   - Fix in `CMakeLists.txt`: split the `MOON_CORE_STACK` / `MOON_SDL_STACK` block into
     `if(WIN32) … elseif(APPLE) plain list … else() --start-group … end` so the GNU flags are only used
     on GNU ld.
5. **Third build (2026-12-15 13:32 on Tofu): LINKS.** `BUILD_EXIT=0` → `build-mac/MoonEngine`,
   9,670,648 B, `Mach-O 64-bit executable arm64`, links only system frameworks (libSystem, libcurl,
   OpenGL, CoreVideo, Cocoa, IOKit, ForceFeedback, Carbon, CoreAudio, AudioToolbox, AVFoundation).
   ld warnings: duplicate `-lm`/miniz/moon_core/moon_physics/moon_platform_common (harmless).
6. **FIRST RUN ON TOFU (2026-12-15 13:34): IT RUNS.** `./MoonEngine ../gt4.iso --sound-bench 21609 4 1200 3000 1 /tmp/mac_bench.wav`
   → EXIT=0, read the ISO, 2560x1440 display, `renderer=opengl`, wrote a 192 KB WAV.
   `arcade TopRoot --pre-race --race-course tsukuba --race-car ka_01 --field-size 12 --no-config --window 640x480
   --shot /tmp/tofu1.png --shot-delay 6` → EXIT=0, 350,980 B PNG; the screen is the real GT4 Single Race
   pre-race grid (6 cars, Ford Ka selected, Tsukuba background) — verified by eye on the copied PNG
   (/mnt/ssd/studio/r19/tofu_apple_silicon_prerace.png). One console line:
   `UNSUPPORTED (log once): POSSIBLE ISSUE: unit 2 GLD_TEXTURE_INDEX_2D is unloadable...` (texture-unit warning,
   frame is intact).
   Paths: macOS user root = `~/.local/share/MoonEngine/MoonEngine/`, saves + Music in
   `~/Library/Application Support/MoonEngine/MoonEngine/`.
7. **Next: drive a race on Tofu.** Tofu has no GT4 ISO yet → copy from Cortex
   `/mnt/ssd/gt4/Gran Turismo 4 (USA) (v2.00).iso` to `~/moonengine/` (in progress), then launch:
   no-arg → studio launcher; `--drive --race-course tsukuba --race-car ...` etc. Then check the GPU
   (MoltenVK vs OpenGL), audio (CoreAudio via SDL), and take the first real screenshot on Tofu.

## Known pitfalls (keep adding)

- `export PATH=/opt/homebrew/bin:$PATH` for every ssh command (non-login shell).
- `--exclude build-mac` in rsync or the Tofu build tree is deleted mid-session.
- Fresh configure dirs always need `pycparser==3.0`; the old Linux `build-linux/` cache doesn't.
- Apple ld64: no `--start-group/--end-group`, no `MSG_DONTWAIT`.
- Native macOS arm64 binaries only build **on** macOS (SDK); Tofu is the builder.

## Next

- Get `MoonEngine` to link, run `--help`/no-arg launcher, screenshot via a window (Tofu has a real GPU).
- Then: Vulkan (MoltenVK) renderer on Tofu, audio (CoreAudio via SDL), gamepad, the GT4 ISO on Tofu.
- Document every new blocker here.

## First race + frame times on Tofu (2026-12-15)

`./MoonEngine ../gt4.iso --drive --ai-lab --ai-lab-all vanilla --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02 --field-size 6 --window 1280x720 --bench-frames 900`
-> the race ran (`hud map: field=6 dots=6`), `bench: frames=900 p10=33.898 median=34.437 p90=34.720 min=33.522 max=35.073 draws=534 gpu_finish=1.094 gpu_first=0.947 gpu_last=0.894` -> **~29 fps, very steady**.

- Same numbers at `--window 2560x1440` and `--window 1280x720`, gpu_finish ~1 ms -> **not GPU-bound**; steady ~34 ms/frame = present/vsync cadence (30 Hz display mode / swapchain), not render work.
- `--renderer vulkan` -> `cannot open a window: Failed to load Vulkan Portability library` - SDL wants `libvulkan.dylib`; brew molten-vk gives `libMoltenVK.dylib` (+ ICD json). Next: link/symlink + `VK_ICD_FILENAMES` to try the Vulkan path on Metal.
- Console noise (harmless): `UNSUPPORTED (log once): POSSIBLE ISSUE: unit 2 GLD_TEXTURE_INDEX_2D is unloadable and bound to sampler type (Float)`.

## R1 — MoltenVK first-frame crash fixed (2026-12-15)

Crash logger added (`main.c`): `moon_fatal_signal` handles SIGSEGV/SIGBUS/SIGABRT/SIGILL on Linux/macOS
POSIX, writes `backtrace_symbols_fd()` to `MOON_CRASH_LOG` (or stderr), keeps the lab crash ring file,
then re-raises the signal. On non-POSIX platforms the old `lab_crash` wiring is unchanged.

Backtrace from Tofu (pre-race, Vulkan):
`draw_mesh -> draw_scene_box -> race_game_draw_pregrid -> ...`, faulting instruction inside inlined
`environment_cache_prepare` at `render3d_environment_cache.inc:39`.

**Root cause:** `environment_cache_prepare` (and `cloud_cache_prepare`) call `glGetBooleanv`, which was
never added to the wrapped GL entry points (`MOON_GL_BASE_FUNCS`). On macOS it resolved to the real
`OpenGL.framework` function; with a MoltenVK/Vulkan context there is no GL dispatch table, so the call
segfaulted. Nothing to do with swapchain/semaphores — it was one unwrapped GL call.

**Fix:** added `glGetBooleanv` to `gl_base.h` (`moon_glGetBooleanv`) and implemented `vkglGetBooleanv`
in `vk_commands.cpp` (returns `State.color_write` for `GL_COLOR_WRITEMASK`, the enable flags for
`GL_DEPTH_TEST`/`GL_BLEND`/`GL_CULL_FACE`/`GL_SCISSOR_TEST`, otherwise converts `vkglGetIntegerv`),
registered with `ENTRY(glGetBooleanv)`. The OpenGL loader picks it up from the shared macro list, so the
GL path is unchanged.

Also fixed the pre-existing Linux build break from the port's `discord_presence.c` edit: Darwin's
`MSG_DONTWAIT`/`MSG_NOSIGNAL`/`SO_NOSIGPIPE` fallbacks are now `__APPLE__`-only, placed after the socket
headers (`_DARWIN_C_SOURCE`), and the socket sets `SO_NOSIGPIPE` on Apple. Linux `MoonEngine` builds again.

**Measured on Tofu:**
- Pre-race Vulkan: `--renderer vulkan --shot /tmp/vk1.png --shot-delay 5` -> EXIT=0, PNG 332,154 B (real
  grid screen, copied to `/mnt/ssd/studio/r1/vk1.png`).
- Race Vulkan: `--drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02 --field-size 6
  --renderer vulkan --shot /tmp/vkrace.png --shot-delay 5` -> EXIT=0, PNG 403,766 B
  (`/mnt/ssd/studio/r1/vkrace.png`).
- Bench (`--bench-frames 400 --drive --ai-lab --ai-lab-all vanilla --race-course tsukuba --race-car
  r34_skyline_gtr_m_nur_02 --field-size 6 --window 2560x1440`):
  - Vulkan: `median=25.992 ms` p10=25.867 p90=26.145 → **38.5 fps** (swapchain present mode IMMEDIATE,
    3 images), gpu_finish=0.634 ms.
  - OpenGL: `median=34.492 ms` → **29.0 fps** (same binary, same run shape).
  - Vulkan is **8.5 ms / +9.5 fps** faster than OpenGL here.

Files: `src/app/main.c`, `src/app/discord_presence.c`, `src/platform/sdl/gl_base.h`,
`src/platform/sdl/vk_commands.cpp`, `docs/PORT-APPLE-SILICON.md`.
Not verified: Windows/Switch/Android builds (not built in this environment; changes are platform-guarded),
live audio/gamepad, and the captain's own launcher route on Tofu.

## R2 — Vulkan per-frame counters, and why 26 ms is not CPU per-draw (2026-12-15)

Added `MOON_VK_STATS=1`: at shutdown (after the `bench:` line) one `vk stats:` block prints per-frame
averages of: `submit` (vkQueueSubmit), `wait_fence`/`wait_fence_ms` (vkWaitForFences count and time),
`wait_idle`/`wait_idle_ms` (vkDeviceWaitIdle), `bind_pipeline` (vkCmdBindPipeline), `bind_desc`,
`desc_update`/`desc_write`/`desc_alloc`, `alloc`/`free` (`vkAllocate*`/`vkFree*`), `draw` (vkCmdDraw),
`transitions` (image layout transitions), `barriers` (memory + pipeline barriers), `passes`,
`bind_vertices`, `set_viewport`/`set_scissor`, `maps` (vkMapMemory calls), `readbacks`, `submit_ms` and
`present_ms` (CPU time in submit/present).

### Before (bench 400, 2560x1440, Enhanced, Vulkan)

`--bench-frames 400 --drive --ai-lab --ai-lab-all vanilla --race-course tsukuba --race-car
r34_skyline_gtr_m_nur_02 --field-size 6 --window 2560x1440 --renderer vulkan`:
`bench: frames=400 p10=25.786 median=25.914 p90=26.087 min=25.605 max=26.295 draws=534`
(38.6 fps; OpenGL same shape `median=34.409` -> 29.1 fps).

`MOON_VK_STATS=1` (455 presented frames, per frame):
```
submit=1.96 wait_fence=1.96 wait_fence_ms=23.469 wait_idle=0.00 wait_idle_ms=0.000
bind_pipeline=501.0 bind_desc=1432.2 desc_update=455.9 desc_write=2434.2 desc_alloc=455.86
alloc=466.78 free=10.54 draw=1432.2 transitions=137.4 barriers=208.1 passes=26.5
bind_vertices=65.6 set_viewport=9.5 set_scissor=8.6 maps=0.004 readbacks=0.000
submit_ms=0.867 present_ms=0.002
```
One command buffer per frame, no per-draw waits, no per-draw readbacks or maps (`maps=0.004`,
`readbacks=0`), CPU `submit_ms=0.867`, and the draw/build cost is ~1 ms. **23.47 ms/frame is
`vkWaitForFences` waiting for the GPU**, not CPU per-draw work (the old `gpu_finish=0.65` was only the
deferred `vkQueueSubmit`; `frame span begin->end` from `MOON_GPU_PROFILE` is 25.0 ms).

### Where the GPU time is (ablations, 2560x1440, 60-90 frames)

| variant | median ms | note |
|---|---|---|
| default Enhanced | 25.9 | full modern material + soft shadow |
| `MOON_FLAT_MATERIAL=1` | 7.18 | replaces the whole material fragment shader with sample+write |
| `graphics.modern_lighting=0` (config-file) | 7.88 | realistic lighting family off |
| `graphics.shadow_filter=1` (Fast 4-tap) | 16.55 | saves ~9.4 ms vs the 16-tap soft shadow |
| `MOON_SHADER_PROBE=3` | 8.66 | drops the lighting/shadow/output block |
| `MOON_MEASURE_GGX_SAMPLES=0` | 24.86 | GGX environment loop ~1 ms |
| `MOON_MEASURE_NO_ENV=1` | 24.77 | env sampling ~1.1 ms |
| `graphics.reflection_quality=3` (Off) | 24.42 | 6-face reflection ~1.5 ms |

Pass profile (`MOON_VK_PASS_TIMES=1`, 2560x1440): main 404-draw pass `pass f97 d130` 12.91 ms,
21-draw pass 1.75 ms, 20x `p52` passes 3.31 ms, 20x `blit 2560x1440 f97->2240x1440` 1.44 ms,
`pass f37 p5285` 1.32 ms, 6x 256x256 reflection faces ~0.8 ms, shadow 433 draws 0.19 ms.

### Gate result: FAILED (< 8 ms not reachable with unchanged visuals)

The hot item is **GPU fragment shading**, dominated by the modern-lighting material shader (~18 ms over
the flat-material floor): soft 16-tap shadow visibility (~9.4 ms) and modern/daylight shading (~8 ms).
The flat-material floor alone is **7.18 ms**, so <8 ms at 2560x1440 leaves <0.8 ms for all lighting and
shadow. The recipe's suspects (command-buffer batching, descriptor churn, per-draw waits/allocations/
readbacks) are not the cost: there is already one command buffer per frame and no per-draw sync/readback;
456 descriptor allocations/updates per frame cost CPU time only (~1 ms total draw recording).

No visual-changing "optimization" was landed. Reaching the target needs a shader-side project: compile
specialised fragment variants (dead-code-eliminate the cloud/atmosphere/night/lamp branches that are
runtime-disabled), reduce the soft-shadow texel fetches while keeping the same weights, or lower the
shadow/lighting quality preset (which changes pixels).

Verified intact: OpenGL bench `median=34.409 ms`; Vulkan pre-race shot exit 0 (377,650 B); Linux
`MoonEngine` build exit 0.

## R3 — fragment cost cut with the same picture (2026-12-15)

Measured at 2560x1440, bench 400. **Before (R2):** `median=25.914 ms` (38.6 fps), `wait_fence_ms=23.469`.
**After (R3):** `median=20.241 ms p10=20.163 p90=20.316 min=19.988 max=20.481` (**49.4 fps**,
**-5.67 ms / -21.9%**). OpenGL unchanged (`34.342 ms`, was `34.409 ms`).

`MOON_VK_STATS=1` before -> after (per frame, 455 frames):
```
submit        1.96 -> 1.96      wait_fence      1.96 -> 1.96
wait_fence_ms 23.469 -> 18.130  wait_idle       0.00 -> 0.00
bind_pipeline 501.0 -> 501.0    bind_desc       1432.2 -> 1432.2
desc_update   455.9 -> 455.9    desc_write      2434.2 -> 2434.2
desc_alloc    455.86 -> 455.86  alloc/free      466.78/10.54 -> 466.78/10.54
draw          1432.2 -> 1432.2  transitions     137.4 -> 135.5
barriers      208.1 -> 205.3    passes          26.5 -> 26.5
maps          0.004 -> 0.004    readbacks       0 -> 0
submit_ms     0.867 -> 0.878    present_ms      0.002 -> 0.003
```

### Candidates measured (kept only what won and kept the picture)

| candidate | result |
|---|---|
| early fragment tests (overdraw) | no win (26.08 ms) and 7,768 px changed (discard/depth-write order) — reverted |
| shadow Gaussian weights hoisted to constants | pixel-identical but no measurable win — reverted |
| branch-free shadow compare (`max(gap,0)`) | pixel-identical, slower (26.02 ms; exp always ran) — reverted |
| scene_fbo -> scene_tex colour blit skipped on Vulkan HDR single-sample (`scene_direct`) | pixel-identical, ~0.15 ms (25.914 -> 25.765) — kept |
| **packed R32UI shadow map + `textureGather`** | **-5.67 ms**, pixel-identical (below) — kept |

The big win: on macOS Vulkan the mapped car-shadow map is stored as one `R32_UINT` texel
(`depth24 | opacity8`, same 4 bytes/texel) and the 4x4 soft filter's four bilinear corners per tap are
fetched with one `textureGather` instead of four `texelFetch` + 3-channel `floor/dot` decodes
(64 fetches -> 16 gathers per fragment). The decode is bit-identical: `float(d)/16777215` and
`float(a)/255` reproduce the old normalized-channel values. Scope: `r3d_shadow_packed()` is
`MOON_PC_VULKAN && __APPLE__` only, so Linux/Windows/Android Vulkan and the OpenGL path keep the
original RGBA8 shader; the lamp-shadow atlas (1536x1024) stays RGBA8. `vk_pipeline` accepts
`usampler2D`, `vk_commands` maps internal format `0x8236` to `VK_FORMAT_R32_UINT` and clears it with
`0x00ffffff`. The `video_volume_shader` path (`sun_rays=2`, off by default) disables its shadow term
when the mapped shadow is packed rather than mis-sampling `R32UI` as float.

### Pixel compare

Deterministic frozen race frame: `MOON_RACE_FREEZE_AT=1234 MOON_RACE_SIM_FRAME_AT=1234
MOON_RACE_SIM_FRAME_SHOT=... --drive --race-course tsukuba --race-car r34_skyline_gtr_m_nur_02
--field-size 6 --window 1280x720 --no-config --renderer vulkan` (the shadow pass is live in that frame:
554 shadow draws). Decoded RGB compare before vs after: **865 differing pixels out of 921,600**, all in
the mini-map player point (bbox x=319..350, y=144..174) which is driven by the time-based `map_blink`
(0.5 s duty); two runs of the *same* new binary differ by 829 px in that same box. **Outside the minimap
region: 0 differing pixels across the whole frame.** Pre-race Vulkan shot exit 0 (377,571 B).

Not verified: Windows runtime, other race frames/fields, `sun_rays=2` volume shadows on packed.
Linux `MoonEngine` build exit 0; Linux Vulkan (llvmpipe) pre-race shot exit 0 with the legacy path.

## R4 — per-pass GPU table and the remaining 19.1 ms (2026-12-15)

`MOON_VK_STATS=1` now also enables the GPU timestamp pool and prints a `vk pass:` line with per-frame
GPU ms per pass bucket (the counters reset when the bench starts, so they cover the bench frames only):

```
vk pass: gpu_ms_per_frame: scene=7.616 sky=1.611 sheen=0.674 car=2.843 car_shadow=0.192
lamp_shadow=0.323 reflect=0.933 post=1.821 hud=0.332 blits=0.841 present=0.056 other=0.165
sum=17.408
```
(430 frames, 400-frame bench; `MOON_VK_STATS=1` turns the pass timestamp pool on, which forces
single-submission ordering and adds ~0.9 ms to the bench: `median=20.252` with stats vs `19.140`
without. Buckets: `scene` = far+world draw passes (opaque and transparent/glass/particles are interleaved
in authored order inside that pass, so there is no separate transparent pass to time; `sheen` is the
road-sheen/line/trail/gadgets pass; `car` = car material passes including the 20 DATE groups; `reflect`
= 6 reflection faces+blits; `post` = HDR tone-map/AO/bloom + edge AA; `hud` = 2D UI batches; `blits` =
DATE copies + final blits; `present` = present submission timestamp; shadows split into `car_shadow`
1040px mapped map and `lamp_shadow` 1536x1024 atlas.)

`MOON_VK_STATS=1` counters after R4 (per frame): `submit=2.08 wait_fence=2.00 wait_fence_ms=18.189
bind_pipeline=530.0 bind_desc=1509.0 desc_update=482.0 desc_write=2575.0 desc_alloc=482.00
alloc=482.05 free=0.00 draw=1509.0 transitions=117.0 barriers=169.1 passes=28.0 bind_vertices=63.0
set_viewport=10.0 set_scissor=9.0 maps=0.000 readbacks=0.000 submit_ms=0.964 present_ms=0.002`
(R3: `submit=1.96 wait_fence=1.96 wait_fence_ms=23.469 draw=1432.2 desc_alloc=455.86
submit_ms=0.867` — the R3 run was unreset over 455 frames and had no pass table.)

### New median (race bench 2560x1440, Vulkan, 400 frames)

**R3: 20.241 ms (49.4 fps). R4: 19.140 ms p10=19.072 p90=19.252 min=18.961 max=19.390 → 52.2 fps.**
OpenGL unchanged: `34.477 ms` (R3 `34.342`, earlier `34.409`). Linux `MoonEngine` build exit 0.

### Accepted (visual-identical)

- Shadow soft filter interior fast path: when the whole 16-tap footprint is inside the shadow map
  (one conservative test per fragment with margin), the 64 corner bounds checks are skipped
  (`shadowCompareNB`/`shadowTapNB`); edge fragments keep the checked path. Per-pixel `1/size`,
  `1/16777215`, `1/255` reciprocals hoisted out of the 64 corners. **-1.10 ms**, frozen-race pixel
  diff 0 outside the mini-map blink dot.
- GPU pass marks added around sky, road sheen, lamp-shadow atlas and mapped car-shadow map so the
  table separates them; stats reset at bench start.

### Rejected after measurement (kept no pixel-changing change)

| candidate | result |
|---|---|
| early fragment tests (overdraw) | no win (26.08 ms) + 7,768 px changed — rejected |
| vectorized 4-corner shadow math | 5 px changed outside minimap (max diff 100) — rejected |
| constant Gaussian tap weights | no speed win; 1-LSB pixel diffs in minimap — rejected |
| branch-free shadow compare | slower (26.02 ms in R3) — rejected |
| zero-alpha early-out per tap/corner | slower (21.29 ms, branches) — rejected |
| DATE destination texture RGBA16F (same-format blit) | pixel-identical, no speed change — rejected |
| post bloom `texelFetch` instead of linear `texture()` | pixel-identical, no speed change — rejected |
| skip scene color clear | pixel-identical on race, no measurable change, unsafe without sky — rejected |
| sky depth-mask off + skip depth clear | 222,694 px changed — rejected |
| `MOON_DATE_NOCOPY` (measurement) | saves 2.18 ms but 57,976 px changed outside minimap; all 20 DATE draws blend + write alpha, so copies cannot be batched — not usable |

### Where the remaining 19.1 ms lives (report)

The largest pass is `scene` (7.62 ms), still dominated by the 4x4 soft shadow filter: an ablation with
`shadowVisibility` returning `(1,0)` put the whole frame at **12.606 ms** before the interior fast path
(vs 20.26 baseline, i.e. ~7.65 ms of shadow math across scene+car), and the interior fast path above
removed 1.1 ms of it. The rest of the 19.1 ms is: `car` 2.84 ms (plus DATE copies/alpha groups measured at
2.18 ms by the `MOON_DATE_NOCOPY` ablation, split across the car/blits buckets), `post` 1.82 ms (HDR tone-map + 25-tap bloom + 16-tap AO),
`sky` 1.61 ms (atmosphere below-horizon + cloud sample), `reflect` 0.93 ms (6 faces), `sheen` 0.67 ms,
`hud` 0.33 ms, `lamp_shadow` 0.32 ms (RGBA8, not float), `car_shadow` 0.19 ms, `present` 0.06 ms, CPU
submit ~0.96 ms.

Reaching <=16.6 ms needs ~2.6 ms more. The two concrete next steps are: (1) DATE without framebuffer
copies via `VK_KHR_dynamic_rendering` + `VK_KHR_dynamic_rendering_local_read` (extension present on
MoltenVK: `dynamic_local_read=1`; `VK_EXT_rasterization_order_attachment_access` is absent, and the
backend is built on `VkRenderPass`), worth 2.18 ms; (2) a further exact reduction of the soft-shadow
filter (still ~6.5 ms across scene+car after the 1.1 ms fast path) — its 16 `textureGather` taps and
64 corner compares/`exp` are the remaining large lever, so only a pixel-exact regrouping (shared
corner cache / unique-texel reuse) can move it.

### Pixel compare

Frozen race frame (`MOON_RACE_FREEZE_AT=1234 MOON_RACE_SIM_FRAME_AT=1234`, 1280x720, `--no-config`,
Vulkan; shadow pass live with 554 draws): R4 vs R3 = **862 px differ, all in the mini-map player dot**
(bbox x=319..350, y=144..174, driven by the time-based `map_blink`; same binary differs ~829 px there
run-to-run); **0 differing pixels outside the minimap across the frame**. Pre-race shot exits 0
(383,556 B PNG) but the pre-grid scene is time-driven: same-binary run-to-run diff is 101,483 px
(33%), so it is not a deterministic pixel gate. Linux Vulkan (llvmpipe) still produces a pre-race shot
but is very slow in software (65 s, asset timeout warnings); Linux `MoonEngine` builds clean.

Not verified: Windows/Switch/Android runtime, other fields/frames, `sun_rays=2`.

## R5 — per-pass table, daylight sky overdraw cut (2026-12-15)

R4 baseline measured again before R5 on Tofu (400-frame race bench, 2560x1440, Vulkan, Enhanced):

```
vk pass: gpu_ms_per_frame: scene=7.610 sky=1.603 sheen=0.670 car=2.924 car_shadow=0.185
lamp_shadow=0.336 reflect=0.928 post=1.682 hud=0.326 blits=0.862 present=0.053 other=0.178
sum=17.356
```
Plain 400-frame median **19.235 ms** (p10=19.156 p90=19.369; R4 commit reported 19.140).
`MOON_VK_STATS=1` adds ~1.2 ms on top of the plain bench (`median=20.122` this run; 430
frames, counters reset at bench start).

### Accepted (visual-identical)

1. **Daylight sky below the horizon is discarded.** The race sky dome is a full-screen mesh
   drawn first; `sceneSky()` only takes the baked-cloud fast map for `ray.y>.015`, so every
   below-horizon sky fragment ran the full 8x4-sample atmosphere integrator (and cloud
   fallback) only to be painted over by the far/world sets. In the shared material fragment
   for `u_daylight==2` (the race sky mesh; guarded off on Switch/Android) fragments with
   `normalize(v_material_ray).y<=.015` now discard. Frozen-race pixel compare: **0 px changed
   outside the minimap blink dot**. `sky` 1.603 -> 0.56 ms.
2. **The daylight sky writes no depth; the depth clear after it is dropped.** For
   `view->daylight>=2` (race sky `s.daylight=2` and the six reflection `env_sky` faces
   `s.daylight=3`) `set_depth` disables depth writes, and the `r3d_clear_depth()` that used to
   follow the dome (in `race_view.c` race sky and `course_reflection`) is skipped because the
   depth buffer still holds the frame/target clear. Authored (`s.daylight==0`) skies keep their
   depth and clear. Frozen-race pixel compare: **0 px outside the blink dot**. `reflect`
   0.928 -> 0.81 ms.

### After (400-frame race bench, 2560x1440, Vulkan)

```
plain:  median=17.843 ms  p10=17.774 p90=17.933 min=17.602 max=18.111  (56.0 fps)
stats:  median=19.013 ms  (MOON_VK_STATS=1)
vk pass: gpu_ms_per_frame: scene=7.654 sky=0.562 sheen=0.676 car=2.941 car_shadow=0.210
lamp_shadow=0.299 reflect=0.811 post=1.545 hud=0.331 blits=1.025 present=0.052 other=0.141
sum=16.247
```
R4 -> R5: **19.235 -> 17.843 ms (-1.39 ms, 51.8 -> 56.0 fps; -1.30 ms vs R4's 19.140
number)**. OpenGL bench: **33.100 ms** (200 frames; R4 34.477) — the shared sky change applies
there too, no regression. Linux `MoonEngine` build exit 0.

### Frozen-race pixel compare and pre-race

Frozen race (`MOON_RACE_FREEZE_AT=1234 MOON_RACE_SIM_FRAME_AT=1234`, 1280x720 `--no-config`,
Vulkan) R5 vs R4: **856 differing px, all inside the minimap player-dot bbox
x=319..350, y=144..174**, max diff 38; **0 px outside** (same binary run-to-run varies there
too because of `map_blink`). Pre-race shot (`arcade TopRoot --pre-race`, 640x480, Vulkan)
renders exit 0 (378,667 / 378,621 B PNGs); its pre-grid is time-driven: same-binary run-to-run
diff is 10,389 px (max 36), R5 vs R4 baseline 196,689 px (loading/animation phase), so it is
not a deterministic pixel gate.

### Rejected ideas (all tested, none committed)

| idea | result |
|---|---|
| shared-material sky fast path before material/shadow chain | pixel-identical but sky only 1.603->1.516 and bench regressed 19.235->19.499 (register pressure for all materials) — rejected |
| dedicated daylight-sky fragment program (no material/shadow/lamp code) | pixel-identical (0 outside minimap) but sky 0.621->0.558 noise, bench 18.308->18.311 — rejected |
| shadow compare early return when alpha<=0 | exact but slower: scene 7.61->7.93, bench 19.235->19.590 (branch divergence) — rejected |
| precomputed 32-entry GGX sample table (full c/s/phi, and c/s/phi with cos/sin runtime) | faster: car 2.916->2.55, bench 18.308->17.849; but **231-233 px changed outside minimap** (max diff 21-30) from GPU vs CPU trig/sqrt rounding — rejected (picture changes) |
| `pow(1.-vh,5.)` / `pow(x,2.)` -> multiplies in modernShade | no measurable speed change (19.235->19.210 noise), rounding differs — rejected |
| `ambientVisibility` sky early return reorder | exact, no measurable change (18.308->18.299 noise) — not kept |
| lamp-shadow atlas 24|8 pack/gather | inspected: atlas is already RGBA8 depth24|opacity8; render is 0.30 ms and lamp sampling is small (car_lamps-off ablation ~0.07 ms) — not worth format change |
| cloud-cache bake hold (`MOON_CLOUD_HOLD`) | sky unchanged (1.600 ms) over 120 frames: the key stays constant during the bench, bake is not the sky cost — not a lever |
| post skip ablations (measurement only) | skip AO post 1.676->0.511, skip bloom 1.676->1.144, skip edgeAA 1.676->1.377; all change pixels, kept as remaining cost report |

### Remaining cost (R5 report)

`scene` 7.65 ms still owns the frame: most is the 16-tap/64-corner soft shadow filter
(R4 interior fast path already took 1.1 ms). `car` 2.94 ms is 32-sample GGX reflection
(~1.0 ms by `MOON_MEASURE_GGX_SAMPLES=0`) plus DATE copies (2.18 ms by `MOON_DATE_NOCOPY`);
`post` 1.55 ms is bloom (25 taps) + AO (16 depth taps) + edge AA; `blits` 1.03 ms is DATE
copies/final blits; `reflect` 0.81, `sheen` 0.68, `sky` 0.56, `hud` 0.33, `car_shadow` 0.21,
`lamp_shadow` 0.30 ms. Reaching <=16.6 ms needs ~1.2 ms more; the concrete next levers are DATE
without framebuffer copies (`VK_KHR_dynamic_rendering_local_read`, backend currently VkRenderPass)
and a pixel-exact regrouping of the soft-shadow corner work, or a visual-identical bloom/AO
rewrite. Not verified: Windows/Switch/Android runtime, other fields/frames, `sun_rays=2`.

## R6 — DATE without copies/blits via dynamic rendering local read (2026-12-16)

R5 state on Tofu was re-measured in this session before changing anything: the plain 400-frame race
bench at 2560x1440 was **15.70–15.73 ms** (the R5 doc's 17.843 ms was another Tofu session; the A/B
below is same-binary/same-session). `MOON_VK_DATE_PROBE=1` on Tofu:

```
vk date: raster_order=0 dynamic_local_read=1 dyn_ext=1 local_ext=1 dsr_ext=1
         dyn_feature=1 local_feature=1 device=Apple M4
```

MoltenVK exposes `VK_KHR_dynamic_rendering`, `VK_KHR_dynamic_rendering_local_read` and
`VK_KHR_depth_stencil_resolve` and reports the `dynamicRendering`/`dynamicRenderingLocalRead`
features; `VK_EXT_rasterization_order_attachment_access` is absent (`raster_order=0`).

### Accepted (visual-identical, gated extension + feature check)

Dynamic rendering local read path in the Vulkan backend (`src/platform/sdl/vk_context.cpp`,
`vk_pipeline.cpp`, `vk_commands.cpp`, `vk_internal.hpp`, `vk_render.h`, `render3d.c`):

- Enable the three KHR device extensions and feature chain only when all three extensions and both
  features are reported, `raster_order` is absent, and `MOON_VK_NO_LOCAL_READ` is unset. Device-creation
  refusal falls back to the classic `VkRenderPass` + DATE-copy path. `moon_vk_framebuffer_fetch()`
  now also reports local read, so `render3d.c` skips the 20 DATE blits/copies and compiles the
  `subpassInput` fragment variant.
- When active, all passes use `vkCmdBeginRenderingKHR`/`vkCmdEndRenderingKHR` with colour layout
  `VK_IMAGE_LAYOUT_RENDERING_LOCAL_READ_KHR`; pipelines use `VkPipelineRenderingCreateInfo` keyed by
  the existing render-pass token formats; colour images get `INPUT_ATTACHMENT_BIT` usage; the input
  attachment descriptor uses the same layout. `clear` begins a dynamic pass too.
- Each DATE draw (`moon_vk_date_fetch(1)` from `date_target_binding`) inserts the required
  framebuffer-local self-dependency (`COLOR_ATTACHMENT_OUTPUT_WRITE -> FRAGMENT_SHADER
  INPUT_ATTACHMENT_READ`, `VK_DEPENDENCY_BY_REGION_BIT`) inside the still-open pass. Removing that
  barrier is 0.6–0.7 ms faster but changes 8,619 px outside the minimap (max diff 141), so it stays.
- `uniform()` now ignores `subpassInput` locations (they are not UBO members).

### After (400-frame race bench, 2560x1440, Vulkan, Enhanced)

```
NEW (local read):       15.242 ms p10=15.123 p90=15.370  /  15.225 ms p10=15.104 p90=15.349
FALLBACK (classic):     15.729 ms p10=15.636 p90=15.875  (MOON_VK_NO_LOCAL_READ=1)
```

Same-binary A/B: **15.729 -> 15.225 ms (-0.50 ms, ~3.2%)**. Gate `<=17.843 ms`: passes. Classic
fallback bench `15.700/15.706` two runs earlier in the session agree. Frozen-race pixel compare
(`MOON_RACE_FREEZE_AT=1234 MOON_RACE_SIM_FRAME_AT=1234`, 1280x720 `--no-config`, Vulkan, R5 baseline
vs R6): **0 differing px outside the minimap dot**, 860 inside the time-driven `map_blink` bbox
(319..350, 144..174), max diff 70; R6 run A vs run B = 0 px anywhere.

Per-pass table (`MOON_VK_STATS=1`, 400 frames, filtered 400 bench frames). Instrumented median
`16.703 ms` (new) / `16.856 ms` (classic fallback earlier same source). Per-pass attribution shifts
between classic and dynamic passes (the per-pass sum is not the plain median):

```
new:      scene=6.290 sky=0.432 sheen=0.607 car=2.366 car_shadow=0.215 lamp_shadow=0.192
          reflect=0.840 post=1.898 hud=0.321 blits=1.055 present=0.027 other=0.151 sum=14.395
fallback: scene=6.284 sky=0.401 sheen=0.560 car=2.495 car_shadow=0.199 lamp_shadow=0.320
          reflect=0.805 post=1.458 hud=0.365 blits=1.021 present=0.065 other=0.148 sum=14.121
```

`MOON_PASS_TRACE=1` (640x480): 37 passes / 28 full-screen -> 17 passes / 8 full-screen per frame
(the 20 DATE pass breaks are gone); barrier counts still 10 clear/9 transfer/5 other.

### Rejected / measured, not committed (all on Tofu unless noted)

| candidate | result |
|---|---|
| local-read DATE without the BY_REGION barrier | 14.512 ms but **8,619 px changed outside minimap** (max 141) — required |
| dynamic rendering still using DATE copies (`MOON_MEASURE_NO_DATE_FETCH=1`) | 15.801/15.817 vs classic copy 15.740/15.765 — dynamic rendering itself is not the missing cost |
| soft-shadow race constants folded (`daylight>0`, 16-tap soft; upper bound for variant) | pixel-identical, 15.075 ms vs 15.15–15.22 noise; no reproducible win, variant keying not worth it |
| AO `distance>=1.5` early skip (exact) | pixel-identical, 15.213 vs 15.116 — no win |
| AO reassociation (cancel camera, distributed ray offset) | 15 px outside changed (max diff 1), 15.195 ms — rejected |
| AO `texelFetch` instead of nearest `texture(z,...)` | pixel-identical, 15.194/15.211 vs 15.15–15.19 — no win |
| AO axes computed once in vertex shader (flat varyings, GPU cos/sin) | 13 px outside changed (max diff 1), 15.791 ms — rejected |
| AO-only post resolve shader when `rays==0` (remove volume/shaft code) | pixel-identical, 15.171 ms vs 15.15–15.19 — no win |
| merge depth+alpha clears in `r3d_begin` (one clear) | pixel-identical, 15.181 vs 15.192 — no win, reverted |
| GENERAL layout instead of `RENDERING_LOCAL_READ_KHR` (bench only) | 15.019/15.192 vs 15.220/15.233 noise; pixel gate not run — kept canonical layout |
| R5's rejected ideas (shadow early alpha/vector math, GGX table, pow multiplies, sky shaders, etc.) | not re-run |

### Verify

- Linux `nice -n 10 cmake --build /home/or/moonengine/build-linux --target MoonEngine -j4` exit 0.
- OpenGL bench (same command, `--renderer opengl --bench-frames 200`, 2560x1440): **28.474 ms**
  (R5 doc 33.100 ms on a different Tofu session; no Vulkan-path change is used by OpenGL).
- Frozen compare above: 0 px outside the minimap; pre-race shot not re-run (time-driven).
- Not verified: Windows/Switch/Android runtime, validation layers, other fields/frames, `sun_rays>0`,
  other drivers exposing local read (only gated + fallback code compiled here; Linux built, not run).
