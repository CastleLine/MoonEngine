/* The phantom pace lock: a phantom forced into an official's car must match
   that official's pace, and must slow when following a slower car. Measures
   the merged classification every 0.5 s; failure prints the numbers. */
#include "race_run.h"
#include "car.h"
#include "specdb.h"
#include "vol.h"
#include "pad_fixed.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAMES 3600
#define SAMPLE 30
#define MAXE 128

int main(int argc, char **argv)
{
    if (argc < 2)
        return 2;
    const char *err = NULL;
    gt4_vol *v = gt4_vol_open(argv[1], &err);
    if (!v) {
        fprintf(stderr, "phantom_pace: %s\n", err ? err : "cannot open disc");
        return 2;
    }
    size_t n = 0;
    uint8_t *labels = gt4_vol_read(v, "/specdb/GT4_US2560/GENERIC_CAR.idi", &n);
    uint32_t slow = 0, fast = 0;
    if (!labels || !gt4_specdb_label(labels, n, "ka_01", &slow) ||
        !gt4_specdb_label(labels, n, "s500_63", &fast)) {
        fprintf(stderr, "phantom_pace: car labels missing\n");
        return 2;
    }
    free(labels);
    gt4_vol_close(v);

    gt4_race_desc d;
    memset(&d, 0, sizeof d);
    snprintf(d.course, sizeof d.course, "grandvalley_east");
    d.cars = 6;
    for (int i = 0; i < 5; i++)
        d.car[i] = slow;
    d.car[5] = fast; /* the official the phantoms clone */
    d.field_size = 12;
    d.ai_difficulty = 2; /* phantoms need a non-vanilla field (engine rule) */
    for (int i = 0; i < 6; i++)
        d.phantom_car[i] = fast;

    char msg[256];
    gt4_race_run *r = gt4_race_run_open(argv[1], &d, msg, sizeof msg);
    if (!r) {
        fprintf(stderr, "phantom_pace: %s\n", msg);
        return 1;
    }
    pad_fixed_car = gt4_race_run_car(r, 0);
    gt4_phys_pad.read = pad_fixed_read;
    gt4_phys_pad.wheel_state = pad_fixed_wheel;
    gt4_phys_pad.write = pad_fixed_write;

    gt4_race_entrant rows[MAXE];
    float prev[MAXE], speed[MAXE];
    int have[MAXE];
    memset(have, 0, sizeof have);
    double sum[2] = {0, 0}, sq[2] = {0, 0};
    int cnt[2] = {0, 0}; /* [0] official 5, [1] phantom 6 */
    double follow = 0, clean = 0;
    int nfollow = 0, nclean = 0;
    int total_laps = 0x7fffffff; /* set from the officials' finish lap */
    int max_ph_lap = 0;

    for (int f = 0; f < FRAMES; f++) {
        if (!gt4_race_run_frame(r)) {
            fprintf(stderr, "phantom_pace: frame %d failed\n", f);
            return 1;
        }
        if (f < 120 || f % SAMPLE)
            continue;
        int nr = gt4_race_run_classification(r, rows, MAXE);
        if (nr < 2)
            continue;
        for (int k = 0; k < nr; k++) {
            int id = rows[k].id;
            if (id < 0 || id >= MAXE)
                continue;
            if (rows[k].official && rows[k].car &&
                GT4_U8(rows[k].car + CAR_POSITION + CAR_BLOCK_FINISH_DRIVE_STARTED)) {
                int ol = (int16_t)GT4_U16(rows[k].car + CAR_POSITION + CAR_BLOCK_LAP_COUNT);
                if (ol > 0 && ol < total_laps)
                    total_laps = ol;
            }
            if (!rows[k].official && rows[k].car) {
                int pl = (int16_t)GT4_U16(rows[k].car + CAR_POSITION + CAR_BLOCK_LAP_COUNT);
                if (pl > max_ph_lap)
                    max_ph_lap = pl;
            }
            if (have[id] && rows[k].progress > prev[id])
                speed[id] = (rows[k].progress - prev[id]) * 2.0f;
            else
                speed[id] = 0.f;
            prev[id] = rows[k].progress;
            have[id] = 1;
            if (rows[k].car && !rows[k].official && id != 0) {
                int pl = (int16_t)GT4_U16(rows[k].car + CAR_POSITION + CAR_BLOCK_LAP_COUNT);
                if (pl > max_ph_lap)
                    max_ph_lap = pl;
            }
        }
        /* place order: rows[0] is the leader; the car ahead of row k is k-1 */
        for (int k = 1; k < nr; k++) {
            if (rows[k].official || rows[k].id >= MAXE)
                continue;
            float gap = rows[k - 1].progress - rows[k].progress;
            if (gap > 0.f && gap <= 12.f) {
                follow += speed[rows[k].id];
                nfollow++;
            } else {
                clean += speed[rows[k].id];
                nclean++;
            }
        }
        int slots[2] = {5, 6};
        for (int s = 0; s < 2; s++) {
            int id = slots[s];
            if (id < MAXE && have[id] && speed[id] > 0.f) {
                sum[s] += speed[id];
                sq[s] += (double)speed[id] * speed[id];
                cnt[s]++;
            }
        }
    }

    double a5 = cnt[0] ? sum[0] / cnt[0] : 0, a6 = cnt[1] ? sum[1] / cnt[1] : 0;
    double v5 = cnt[0] ? sq[0] / cnt[0] - a5 * a5 : 0, v6 = cnt[1] ? sq[1] / cnt[1] - a6 * a6 : 0;
    double sd5 = v5 > 0 ? sqrt(v5) : 0, sd6 = v6 > 0 ? sqrt(v6) : 0;
    double fam = nfollow ? follow / nfollow : 0, cam = nclean ? clean / nclean : 0;
    double diff = a5 > 0 ? fabs(a6 - a5) / a5 * 100.0 : 100.0;
    double sdr = sd5 > 0 ? fabs(sd6 - sd5) / sd5 * 100.0 : 100.0;
    printf("phantom_pace: same-car official5 avg %.2f sd %.2f | phantom6 avg %.2f sd %.2f "
           "= %.2f%% avg, %.1f%% sd\n",
           a5, sd5, a6, sd6, diff, sdr);
    printf("phantom_pace: following %.2f (%d) vs clean %.2f (%d) m/s\n", fam, nfollow, cam,
           nclean);
    gt4_race_run_close(r);

    int ok = diff <= 1.0 && sdr <= 15.0 && nfollow > 0 && nclean > 0 && fam < cam &&
             max_ph_lap <= total_laps;
    if (!ok) {
        fprintf(stderr,
                "phantom_pace FAIL: avg6=%.2f avg5=%.2f diff=%.2f%% (limit 1), sd6=%.2f sd5=%.2f "
                "sdr=%.1f%% (limit 15), follow=%.2f clean=%.2f (must be lower), "
                "max phantom lap=%d (race %d)\n",
                a6, a5, diff, sd6, sd5, sdr, fam, cam, max_ph_lap, total_laps);
        return 1;
    }
    puts("phantom_pace: PASS");
    return 0;
}
