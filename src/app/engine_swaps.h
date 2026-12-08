/* Engine swaps that belong to one owned car (see engine_swaps.c). */
#ifndef MOON_ENGINE_SWAPS_H
#define MOON_ENGINE_SWAPS_H

#include <stdint.h>

/* 1 if this owned garage slot has a swap recorded, with the donor car key. */
int moon_engine_swap_get(int slot, uint64_t *donor);
/* the donor's name as recorded, or NULL */
const char *moon_engine_swap_name(int slot);
/* record (or clear, with donor == 0) a swap; rewrites the file */
int moon_engine_swap_set(int slot, uint64_t donor, const char *name);

#endif
