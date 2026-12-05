/* Engine rule: VANILLA means GT4 untouched, so a requested phantom field is
   cut to the six officials before any phantom entity is built. */
#include "race_run.h"
#include "vol.h"
#include "specdb.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int field_is_official(gt4_race_run *r)
{
    if (gt4_race_run_cars(r) != MOON_CONDUCTOR_CARS)
        return 0;
    if (gt4_race_run_phantom_count(r) != 0)
        return 0;
    if (gt4_race_run_field_size(r) != MOON_CONDUCTOR_CARS)
        return 0;
    for (int i = 0; i < MOON_MAX_PHANTOMS; i++)
        if (gt4_race_run_phantom_car(r, i) != 0)
            return 0;
    return 1;
}

int main(int argc, char **argv)
{
    const char *err = NULL;
    gt4_vol *v;
    uint8_t *labels;
    size_t n = 0;
    uint32_t car = 0;
    gt4_race_desc d;
    char msg[256];
    if (argc < 2) {
        fprintf(stderr, "vanilla_phantoms: need the disc image\n");
        return 2;
    }
    v = gt4_vol_open(argv[1], &err);
    if (!v) {
        fprintf(stderr, "vanilla_phantoms: %s\n", err ? err : "cannot open disc");
        return 2;
    }
    labels = gt4_vol_read(v, "/specdb/GT4_US2560/GENERIC_CAR.idi", &n);
    if (!labels || !gt4_specdb_label(labels, n, "ka_01", &car)) {
        fprintf(stderr, "vanilla_phantoms: car label missing\n");
        gt4_vol_close(v);
        return 2;
    }
    free(labels);
    gt4_vol_close(v);

    memset(&d, 0, sizeof d);
    snprintf(d.course, sizeof d.course, "tsukuba");
    d.cars = MOON_CONDUCTOR_CARS;
    for (int i = 0; i < d.cars; i++)
        d.car[i] = car;
    d.field_size = 12; /* six extra phantoms requested */
    for (int j = 0; j < 6; j++)
        d.phantom_car[j] = car;
    d.ai_difficulty = 0; /* VANILLA */
    gt4_race_run *r = gt4_race_run_open(argv[1], &d, msg, sizeof msg);
    if (!r) {
        fprintf(stderr, "vanilla_phantoms: open failed: %s\n", msg);
        return 1;
    }
    if (!gt4_race_run_phantoms_refused(r) || !field_is_official(r)) {
        fprintf(stderr,
                "vanilla_phantoms: FAIL refused=%d cars=%d phantoms=%d field=%d\n",
                gt4_race_run_phantoms_refused(r), gt4_race_run_cars(r),
                gt4_race_run_phantom_count(r), gt4_race_run_field_size(r));
        gt4_race_run_close(r);
        return 1;
    }
    gt4_race_run_close(r);

    /* And a non-vanilla mode still builds the requested field. */
    d.ai_difficulty = 2;
    r = gt4_race_run_open(argv[1], &d, msg, sizeof msg);
    if (!r) {
        fprintf(stderr, "vanilla_phantoms: medium open failed: %s\n", msg);
        return 1;
    }
    if (gt4_race_run_phantom_count(r) != 6 || gt4_race_run_field_size(r) != 12) {
        fprintf(stderr, "vanilla_phantoms: FAIL medium phantoms=%d field=%d\n",
                gt4_race_run_phantom_count(r), gt4_race_run_field_size(r));
        gt4_race_run_close(r);
        return 1;
    }
    gt4_race_run_close(r);
    printf("vanilla_phantoms: PASS\n");
    return 0;
}
