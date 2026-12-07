/* MOON_CPU_PROFILE render-stage sub-timers. Off by default; when off no clocks
   are read and no buckets accumulate. Shared by main.c (report), video_gl.c
   (2D flush) and vk_context.cpp (submit/wait/acquire/blit). */
#ifndef MOON_FRAME_PROFILE_H
#define MOON_FRAME_PROFILE_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum {
    MOON_FP_BEGIN = 0,
    MOON_FP_DRAW,
    MOON_FP_SUBMIT,
    MOON_FP_FENCEWAIT,
    MOON_FP_ACQUIRE,
    MOON_FP_BLIT,
    MOON_FP_HUD,
    MOON_FP_COUNT
};
void moon_frame_profile_set_enabled(int on);
int moon_frame_profile_is_on(void);
void moon_frame_profile_add(int stage, uint64_t ns);
uint64_t moon_frame_profile_get(int stage);
void moon_frame_profile_reset(void);
#ifdef __cplusplus
}
#endif
#endif
