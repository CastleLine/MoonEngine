/* Engine swaps that belong to one owned car.
 *
 * The captain's rule: a swap is a property of HIS car, not of the model. Two
 * owned copies of the same kei must be able to differ. The garage already gives
 * every owned car a stable slot (garage_index), so the swap is keyed by that
 * slot and stored beside the other Moon files, never inside the original save.
 *
 * File: <user>/MoonEngine/engine-swaps.ini
 *   slot <n> <donor car key in hex> <donor name, free text>
 * Lines starting with # are ignored; the name is only there to be shown.
 */
#include "engine_swaps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    int loaded;
    struct {
        int slot;
        uint64_t donor;
        char name[64];
    } entry[64];
    int count;
} swaps;

static const char *swaps_path(char *buf, size_t len)
{
    const char *home = getenv("HOME");
    if (!home || !*home)
        return NULL;
    snprintf(buf, len, "%s/.local/share/MoonEngine/engine-swaps.ini", home);
    return buf;
}

static void swaps_load(void)
{
    if (swaps.loaded)
        return;
    swaps.loaded = 1;
    swaps.count = 0;
    char path[512];
    if (!swaps_path(path, sizeof path))
        return;
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[256];
    while (fgets(line, sizeof line, f) && swaps.count < 64) {
        if (line[0] == '#' || line[0] == '\n')
            continue;
        int slot = -1;
        unsigned long long donor = 0;
        char name[64] = "";
        if (sscanf(line, "slot %d %llx %63[^\n]", &slot, &donor, name) < 2)
            continue;
        if (slot < 0 || donor == 0)
            continue;
        swaps.entry[swaps.count].slot = slot;
        swaps.entry[swaps.count].donor = (uint64_t)donor;
        snprintf(swaps.entry[swaps.count].name, sizeof swaps.entry[0].name, "%s", name);
        swaps.count++;
    }
    fclose(f);
}

int moon_engine_swap_get(int slot, uint64_t *donor)
{
    swaps_load();
    for (int i = 0; i < swaps.count; i++)
        if (swaps.entry[i].slot == slot) {
            if (donor)
                *donor = swaps.entry[i].donor;
            return 1;
        }
    return 0;
}

const char *moon_engine_swap_name(int slot)
{
    swaps_load();
    for (int i = 0; i < swaps.count; i++)
        if (swaps.entry[i].slot == slot)
            return swaps.entry[i].name[0] ? swaps.entry[i].name : NULL;
    return NULL;
}

int moon_engine_swap_set(int slot, uint64_t donor, const char *name)
{
    swaps_load();
    int at = -1;
    for (int i = 0; i < swaps.count; i++)
        if (swaps.entry[i].slot == slot)
            at = i;
    if (donor == 0) {
        if (at >= 0) {
            for (int i = at; i + 1 < swaps.count; i++)
                swaps.entry[i] = swaps.entry[i + 1];
            swaps.count--;
        }
    } else {
        if (at < 0) {
            if (swaps.count >= 64)
                return 0;
            at = swaps.count++;
            swaps.entry[at].slot = slot;
        }
        swaps.entry[at].donor = donor;
        snprintf(swaps.entry[at].name, sizeof swaps.entry[0].name, "%s", name ? name : "");
    }
    char path[512];
    if (!swaps_path(path, sizeof path))
        return 0;
    FILE *f = fopen(path, "w");
    if (!f)
        return 0;
    fprintf(f, "# Moon Engine: engine swaps, one line per owned garage slot.\n");
    fprintf(f, "# slot <garage index> <donor car key hex> <donor name>\n");
    for (int i = 0; i < swaps.count; i++)
        fprintf(f, "slot %d %llx %s\n", swaps.entry[i].slot,
                (unsigned long long)swaps.entry[i].donor, swaps.entry[i].name);
    fclose(f);
    return 1;
}
