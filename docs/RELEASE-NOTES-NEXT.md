# Release notes — next stable

Draft for the captain's approval before it goes into a release body. No emojis, ever.

## THE BIG ONE — a massive optimization pass

The engine is dramatically faster, on weak hardware most of all. This is the largest
performance change since the project began, and it is not a graphics-quality trade: the same
pixels are drawn, in the same order. What changed is where the frame time was going.

Measured on the weakest test machine we own (a 2019 ultrabook, Intel UHD 620 integrated
graphics, 1600x900, Vulkan, Performance preset):

| | before | after |
|---|---|---|
| frame time | 45.6 ms | ~10-12 ms |
| frame rate | ~22 fps | **~85-95 fps** |
| worst frame (stutter) | 45-53 ms | 19-31 ms |

What was actually wrong:

1. **Vsync was costing two full refreshes per frame.** On this driver class
   `vkAcquireNextImageKHR` blocked ~33 ms per frame waiting for a free swapchain image; adding
   more swapchain images did not help. Present is now always uncapped (IMMEDIATE) and the vsync
   setting has been removed from the game entirely.
2. **Every frame waited for the previous one to finish displaying.** The present submission now
   rotates to a spare command buffer, so the next frame is recorded while the current one is
   still being scanned out to the screen.
3. **Four offscreen render targets were being allocated from scratch every single frame.** They
   are now allocated once per size and reused. This is what removed most of the stutter.

Also in this pass: the scene's contents turned out not to be the cost at all — removing cars,
sky, scenery or the entire track changed the frame time by nothing. Anyone profiling this engine
in the future should start with presentation and per-frame allocations, not draw calls.

## Smaller items

- Frame-loop stage timers (`MOON_CPU_PROFILE=1`): input, audio, update, render, present, wait.
- Texture-traffic counters (`MOON_VK_TEXSTATS=1`): uploads, bytes, rebinds, images created.
- Acquire/present timers (`MOON_VK_TIMING=1`) — the instrument that found the vsync stall.
