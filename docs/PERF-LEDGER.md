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

1. Remove the per-frame fence wait: submit, keep the buffer in flight, wait only when the
   buffer is reused (double buffering). Expected to recover most of the ~22 ms.
2. After that, re-measure: at 800x450 the GPU is 16.8 ms, so 60 fps needs the stall gone.
3. Only then look at fill cost (per-pixel shader work, overdraw) — with the same ledger rule:
   measure, record, decide.

## Rule for every entry

Number first, opinion second. A failed gate is a result, not a failure. Anything not
measured is written as "not measured".
