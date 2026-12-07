# PERF LEDGER — Moon Engine on weak GPUs

Everything measured, guessed, confirmed, rejected. Written so any of it can be reverted or resumed.
Target (captain's words): **"I really want the game to run on a potato."**

## Where we are

* Quest machine: **Shiro** (Panasonic SV9, i5-10310U, Intel UHD 620, Win 11, Vulkan only —
  its OpenGL is 1.1 and the engine refuses: `GL 3.x is not supported`).
* Renderer under test: Vulkan. Race: `--drive --race-course tsukuba`, classic graphics.
* Bench tool: `--bench-frames 900` (engine's own frame timer) + `MOON_GPU_PROFILE=1`.
* Shiro helper scripts live in `C:\Moon Engine\` (`bench600.ps1`, `span.ps1`, `usage.ps1`).

## Measured numbers (Shiro, Vulkan, classic)

| case | frame median | GPU per frame | notes |
|---|---|---|---|
| 1600x900, classic | 48.6 ms (20.6 fps) | 34.8 ms | 514 draws |
| 1200x675, classic | 42.8 ms | 28.9 ms | |
| 800x450, classic | 39.0 ms | 16.8 ms | GPU would allow 60 fps |
| 1600x900, enhanced | 131.5 ms | 123.7 ms | default preset, no options.ini |
| 1600x900, preset=Performance | 46.8 ms | 42.6 ms | modern shaders are NOT the cost |
| 1600x900, vsync=0 key | 50.2 ms | 35.0 ms | key did not take effect: log still says `present mode=FIFO vsync=1` |

CPU side, measured with `MOON_VK_COUNTS=1`: draw recording is **0.02–0.5 ms/frame**
(`cpu_per_draw` ≈ 0.0001 ms). 7,516 draws and 7,516 descriptor binds per 60 frames
(≈125 draws/frame), batching counter ≈ 0 — the CPU is not the wall, whatever it looks like.

Live counters during a run (`usage.ps1`): CPU 14.4 % avg / 24.8 % peak of 8 threads,
GPU 3D 23.5 % avg with 85–96 % spikes. Neither unit saturates — the frame is **serialized**.

## Findings in order

1. **Not the CPU.** 0.25 ms of draw recording per frame.
2. **Not pass churn.** ~4 pass breaks per frame (`pass 1600x900 f37 d130 p18` etc.).
   An earlier "dozens of pass + blit pairs" reading was a misread of the profiler output.
3. **The scene pass is the cost.** Labelled passes sum to ~4 ms; the main scene pass has
   no timestamp of its own, so it owns the remaining ~30 ms.
4. **Fill-bound.** Halving resolution halves GPU time (34.8 → 16.8 ms). Cost scales with
   pixels, not with draw count.
5. **The fixed overhead.** At 800x450 the GPU needs 16.8 ms yet the frame is 39 ms.
   ~22 ms is spent waiting, and `vk_context.cpp:226-248` shows why: `flush()` submits and
   then `reset_submission()` **waits on that same fence immediately** — a full CPU/GPU
   serialization every frame, on top of FIFO vsync.

## Decision log

* `revert-point-pre-perf` (tag) = `15d0db9` — the instrumentation-only state, before any
  render change. `git checkout revert-point-pre-perf` is the documented way back.
* Work branch: `perf/one-pass-one-blit`. `main` is untouched by render experiments.
* Instrumentation kept (harmless, env-gated): `frame_begin` / `frame_end` marks in
  `video_gl.c`, a `frame span` print and a scene mark in `vk_context.cpp`
  (`MOON_VK_PASS_TIMES=1`, `MOON_GPU_PROFILE=1`).
* **Rejected idea:** "just render at 640x448". The captain is right — emulators upscale to
  native and still hit 60. Lowering resolution alone is not the answer; it is only a
  diagnostic. It stays available as `graphics.render_scale` (0 = 0.5x, 1 = 0.75x, 2 = 1x).

## Open work

1. ~~Remove the per-frame fence wait~~ — landed `4059934` on `perf/one-pass-one-blit`.
   `flush()` submits and returns; `begin()` waits only when a buffer is re-used; `present()`
   reuses the existing spare and waits on the older submission. `read()` and arena-overflow
   keep waiting (they touch the submitted buffer). `MOON_VK_NO_DEFER=1` restores the old
   immediate-wait path for A/B.
   Chef's gate on Cortex: build 0, `bench: frames=300` clean, capture frame non-black,
   deterministic fixture byte-identical with and without the flag, 6/6 `vulkan_*` ctests.
   **Not measured on Cortex** (llvmpipe, 148 ms/frame): the actual win needs Shiro.
2. Re-measure on Shiro: same command, `MOON_VK_NO_DEFER=1` vs default.
3. Only then look at fill cost (per-pixel shader work, overdraw) — with the same ledger rule:
   measure, record, decide.

## A/B result — fence deferral (Shiro, 600 frames, preset=Performance, 1600x900)

| path | median | GPU | note |
|---|---|---|---|
| `MOON_VK_NO_DEFER=1` (old) | 38.06 ms | 31.2 ms | clean exit, no errors |
| default (deferred) | 40.06 ms | 31.7 ms | clean exit, no errors |

**Verdict: no win, hypothesis rejected.** The 22 ms stall I chased was mostly the old
preset, not the fence: at preset=Performance the frame is 38 ms with 31.2 ms of GPU — the
frame is GPU-bound on the scene pass. The deferral is correct and pixel-identical, so it
stays on this branch, but it is not the fix and must not be presented as one.

Side finding worth keeping: preset=Classic still renders modern shading (video_settings.c
treats only "Performance" as non-enhanced), which is why Classic measured 48.6 ms and
Performance 38 ms on the same scene.

## Next: the scene's per-pixel cost

The scene pass is ~31 ms for 1.44 MP ≈ 21 ms/MP on the UHD 620. To reach 60 fps it must
fall under 16.7 ms, i.e. roughly half. Measure before touching shaders:
1. Resolution sweep under preset=Performance (1600x900 / 1200x675 / 800x450) to confirm the
   cost is still purely fill-bound now that the preset is honest.
2. Overdraw estimate for the scene pass (how many full-screen-equivalents we fill).
Only then pick: cheaper fragment work, overdraw cuts, or a real resolution-scaling default.

## Bisect + present path (Shiro, 400 frames each, MOON_BENCH_NO_SYNC=1 where noted)

Scene bisect — each run removes exactly one draw, everything else identical:

| variant | median | draws |
|---|---|---|
| baseline | 45.77 ms | 523 |
| no sky quad | 45.58 ms | 523 |
| no sky dome | 45.82 ms | 522 |
| no far scenery | 45.60 ms | 503 |
| **no world/track** | **45.59 ms** | **177** |
| no cars (earlier) | 45.63 ms | 424 |

**Every variant is identical.** Removing 346 of 523 draws changes nothing. The frame cost is
NOT in the scene — it is a fixed ~45.6 ms floor outside the draws.

Present path, with the benchmark's forced GPU sync disabled:

| run | median | present mode |
|---|---|---|
| vsync on | 43.6 ms (23 fps) | FIFO |
| vsync off | **24.6 ms (40.7 fps)** | IMMEDIATE |

So: the machine's real capability at 1600x900 is **24.6 ms**, and FIFO present adds **~19 ms**
per frame — a 24.6 ms frame should quantise to two refreshes (~33 ms), so we are burning an
extra vblank in the present path.

## Next

1. Present path: why an extra vblank (`vk_context.cpp:862-935` — acquire waits
   `UINT64_MAX`, then a full-frame blit into the swapchain image, then present). Check the
   reported `swapchain images=` count before changing anything.
2. After that lands, the remaining gap is 24.6 ms → 16.7 ms of real GPU work.

## Acquire overlap — change landed, Shiro number still missing

The acquire cost two refreshes because the frame's render commands were recorded into the
same command buffer as the present blit and were only submitted **after**
`vkAcquireNextImageKHR` returned, so the GPU had nothing queued during the vblank wait.

Change in `Context::present` (`vk_context.cpp`): under FIFO, with the frame still recording,
probe the image first with `vkAcquireNextImageKHR(..., 0)`.
- image already free → keep render + blit in one submission (unchanged immediate path;
  `vulkan_submission` still sees 120 submissions / 120 frames);
- `VK_TIMEOUT`/`VK_NOT_READY` → `flush()` the render submission first, rotate to the spare,
  then block for the image, so the GPU runs during the wait and only the blit remains after it.

Gated on `!split_present && !low_latency && defer_submission`; `MOON_VK_NO_DEFER`,
`MOON_VK_SPLIT_PRESENT`, the pass profiler and the vsync-off / probe path keep their old
single-submission behaviour. No GL path touched. `MOON_VK_TIMING`, `MOON_VK_IMAGES` unchanged.

Cortex gates (llvmpipe — **no real GPU**): build 0; `vulkan_frame`, `vulkan_frame_negative`,
`vulkan_implicit_close`, `vulkan_implicit_close_negative` pass (pixels identical);
`vulkan_surface`, `vulkan_variants`, `vulkan_cache`, `vulkan_submission` pass. Headless Tsukuba
autopilot, `--renderer vulkan --drive --race-course tsukuba --bench-frames 200` → exit 0,
1280x720 capture, mean 60.6, 74.6 % of pixels lit (non-black). With `MOON_VK_TIMING=1` the line
still prints (`acquire=0.00 ms present=63.77 ms` on llvmpipe — the wait moved into present, the
total is what matters).

**Not measured on Shiro.** Same command as the A/B above, `MOON_VK_TIMING=1
MOON_BENCH_NO_SYNC=1`, vsync on: if median frame does not fall from 45.6 ms, this is a rejected
hypothesis; if the wait merely moves from acquire to present without moving the median, reject it.

## Campaign result (2026-12-07, Shiro / Intel UHD 620, Vulkan, 1600x900, Performance preset)

| step | median | p90 | max | note |
|---|---|---|---|---|
| baseline (FIFO) | 45.6 ms | 46.7 | 59 | 22 fps, unusable |
| fence deferral | 40.1 ms | 46.4 | 56 | no win, kept on branch only |
| submit rotation to spare | 11.5 ms\* | 13.4 | 86 | \*that run had vsync off |
| vsync removed (IMMEDIATE default) | 11.7-12.2 ms | 17-19 | 45-53 | three runs |
| offscreen targets reused | 10.8-12.9 ms | 12.6-17.9 | **19-31** | **spikes cut, median same** |

Final: **~83-90 fps** on the worst machine we own, with the hitch tail roughly halved.

What actually mattered, in order:
1. **vsync/FIFO** — `vkAcquireNextImageKHR` blocked 32.9 ms per frame on this driver; extra
   swapchain images (3/4/5) and splitting the render submission did not help. Present mode is now
   IMMEDIATE and the setting is gone from the product.
2. **Submit rotation** (`076c2e9`) — the present submission moves to the spare so the next frame
   records while it scans out.
3. **Four per-frame offscreen image allocations** (`456f617`) — env/sheen targets are now reused
   per size; this is what cut the 45-53 ms spikes to 19-31 ms.

Dead ends, recorded so nobody repeats them:
- Cars, sky, far scenery and the whole track removed one at a time: **all identical** (~45.6 ms).
  The scene was never the cost.
- Descriptor bind cache: correct but **0 hits** — every draw reserves a fresh uniform slice, so no
  two binds are identical. Cutting that churn needs push constants or uniform dedup.
- Extra swapchain images; split present submission; fence deferral.

Open, not done: memory sits at ~1.36 GB working set (PCSX2: 300-600 MB) — captain says fine for now.

## Rule for every entry

Number first, opinion second. A failed gate is a result, not a failure. Anything not
measured is written as "not measured".

## vsync removed — present mode is always uncapped (2026-12-07)

Captain's decision: "Yes off by default. Always. Actually delete vsync in general".

Measured on Shiro (Intel UHD 620, Vulkan, 1600x900): vsync off / `IMMEDIATE` gives a
**11.5 ms median (86 fps)**; vsync on / `FIFO` gives **45.6 ms (22 fps)**, where
`vkAcquireNextImageKHR` alone blocks **32.9 ms** (`MOON_VK_TIMING`). Extra swapchain images
(3/4/5) and splitting the render submission did not help. FIFO is unusable on this driver
class, so the engine never selects it again: swapchain creation prefers `IMMEDIATE`, then
`MAILBOX`, and only falls back to `FIFO` (one log line) when neither is supported. The
`vsync` setting, `--vsync` flag, both menu rows, its config key and the SDL swap-interval
call are gone; an old options file with the key still loads and ignores it. `MOON_VK_TIMING`,
`MOON_VK_IMAGES`, `MOON_VK_NO_DEFER`, the profiler and the deferred pipeline are unchanged.
