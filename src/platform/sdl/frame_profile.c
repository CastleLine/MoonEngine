/* MOON_CPU_PROFILE render-stage sub-timers (see frame_profile.h).
   Lives in its own unit because every renderer needs it: video_gl.c used to
   own it, which left the deko3d (Switch) build with undefined references. */
#include "frame_profile.h"
#include <string.h>

static int moon_fp_on;
static uint64_t moon_fp_ns[MOON_FP_COUNT];

void moon_frame_profile_set_enabled(int on)
{
    moon_fp_on = on != 0;
    if (!moon_fp_on)
        moon_frame_profile_reset();
}

int moon_frame_profile_is_on(void) { return moon_fp_on; }

void moon_frame_profile_add(int stage, uint64_t ns)
{
    if (moon_fp_on && ns && stage >= 0 && stage < MOON_FP_COUNT)
        moon_fp_ns[stage] += ns;
}

uint64_t moon_frame_profile_get(int stage)
{
    return stage >= 0 && stage < MOON_FP_COUNT ? moon_fp_ns[stage] : 0;
}

void moon_frame_profile_reset(void) { memset(moon_fp_ns, 0, sizeof moon_fp_ns); }
