/* Pick a slower sports car from the disc's own car table and ratings.
   usage: gt4car_pick <disc.iso> <hero-code> */
#include "arcade.h"
#include "physics/race_run.h"
#include "specdb.h"
#include "vol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv)
{
    const char *err = NULL;
    gt4_vol *v;
    gt4_arcade *arc;
    gt4_car_ratings *ratings;
    uint8_t *labels;
    size_t n = 0;
    int hhp = 0, hkg = 0;
    uint64_t hk;
    double lo, hi, best_pwr = -1;
    char best[64] = "";
    int best_hp = 0;
    if (argc < 3) {
        fprintf(stderr, "usage: %s <disc.iso> <hero-code>\n", argv[0]);
        return 2;
    }
    v = gt4_vol_open(argv[1], &err);
    if (!v) {
        fprintf(stderr, "%s\n", err ? err : "cannot open disc");
        return 1;
    }
    arc = gt4_arcade_open(v);
    ratings = gt4_car_ratings_open(argv[1]);
    labels = gt4_vol_read(v, "/specdb/GT4_US2560/GENERIC_CAR.idi", &n);
    if (!arc || !ratings || !labels) {
        fprintf(stderr, "cannot load car tables\n");
        return 1;
    }
    hk = gt4_arcade_car_key(arc, argv[2]);
    if (hk == UINT64_MAX || !gt4_car_ratings_spec(ratings, hk, &hhp, &hkg) || hkg <= 0) {
        fprintf(stderr, "unknown hero car %s\n", argv[2]);
        return 1;
    }
    lo = hhp * 0.65;
    hi = hhp * 0.80;
    printf("hero %s hp=%d kg=%d pwr=%.2f band=%.1f..%.1f\n", argv[2], hhp, hkg,
           (double)hhp * 1000.0 / hkg, lo, hi);
    for (size_t i = 0; i < gt4_specdb_idi_count(labels, n); i++) {
        const char *label = NULL;
        uint32_t id = 0;
        uint64_t key;
        int hp = 0, kg = 0;
        double pwr;
        if (!gt4_specdb_idi_at(labels, n, i, &label, &id) || !label || !label[0])
            continue;
        key = gt4_arcade_car_key(arc, label);
        if (key == UINT64_MAX || !gt4_car_ratings_spec(ratings, key, &hp, &kg) || kg <= 0)
            continue;
        if (hp < lo || hp > hi)
            continue;
        pwr = (double)hp * 1000.0 / kg;
        printf("ai lab car pick: code=%s hp=%d pwr=%.2f\n", label, hp, pwr);
        if (pwr > best_pwr) {
            best_pwr = pwr;
            best_hp = hp;
            snprintf(best, sizeof best, "%s", label);
        }
    }
    if (best[0])
        printf("best %s hp=%d pwr=%.2f\n", best, best_hp, best_pwr);
    else
        printf("best none\n");
    free(labels);
    gt4_car_ratings_close(ratings);
    gt4_arcade_close(arc);
    gt4_vol_close(v);
    return best[0] ? 0 : 1;
}
