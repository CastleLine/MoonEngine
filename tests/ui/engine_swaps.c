/* The swap list: one line per owned garage slot, and it must survive a rewrite
   without disturbing other slots. */
#include "../../src/app/engine_swaps.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails;
#define CHECK(c)                                                                   \
    do {                                                                           \
        if (!(c)) {                                                                \
            printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c);                     \
            fails++;                                                               \
        }                                                                          \
    } while (0)

int main(void)
{
    char dir[] = "/tmp/moon-swaps-XXXXXX";
    if (!mkdtemp(dir)) {
        printf("FAIL cannot make a temp dir\n");
        return 1;
    }
    char home[256];
    snprintf(home, sizeof home, "%s", dir);
    setenv("HOME", home, 1);
    char sub[300];
    snprintf(sub, sizeof sub, "%s/.local/share/MoonEngine", home);
    char cmd[400];
    snprintf(cmd, sizeof cmd, "mkdir -p '%s'", sub);
    if (system(cmd) != 0) {
        printf("FAIL cannot create the data dir\n");
        return 1;
    }

    uint64_t donor = 0;
    CHECK(moon_engine_swap_get(3, &donor) == 0);
    CHECK(moon_engine_swap_set(3, 0x35b, "r34_skyline_gtr_m_nur_02") == 1);
    CHECK(moon_engine_swap_set(7, 0x4d2, "nsx_99") == 1);
    CHECK(moon_engine_swap_get(3, &donor) == 1 && donor == 0x35b);
    CHECK(moon_engine_swap_get(7, &donor) == 1 && donor == 0x4d2);
    CHECK(moon_engine_swap_get(4, &donor) == 0);
    CHECK(moon_engine_swap_name(3) && !strcmp(moon_engine_swap_name(3), "r34_skyline_gtr_m_nur_02"));
    CHECK(moon_engine_swap_set(3, 0, NULL) == 1);
    CHECK(moon_engine_swap_get(3, &donor) == 0);
    CHECK(moon_engine_swap_get(7, &donor) == 1 && donor == 0x4d2);

    snprintf(cmd, sizeof cmd, "rm -rf '%s'", dir);
    (void)system(cmd);
    printf(fails ? "FAILURES %d\n" : "ok\n", fails);
    return fails ? 1 : 0;
}
