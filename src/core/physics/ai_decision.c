/* The lab's decision layer: one awareness pass over the whole field (player,
   officials and phantoms), forward projection, look-ahead, a continuous
   lateral choice and the resulting decision. It reads the live model and
   chooses inputs; the only guest writes in the difficulty system remain the
   five profile fields in race_run.c. Lab only: a normal race never calls it. */
#include "race_run.h"

#include "car.h"
#include "fields_conductor.h"

#include <math.h>
#include <string.h>

#define PI_F 3.14159265f
#define CLEAR_MAX 6.0f
#define CAR_HALF_WIDTH 0.9f

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/* The car's lateral offset from the centre of the line it is running. */
static float line_lateral(uint32_t lines, int line, float dist, float x, int *ok)
{
    float q[3];
    *ok = 0;
    if (line < 0 || !gt4_line_course_point(lines, line, dist, q))
        return 0.f;
    /* line points are world x, ground height, render z (z = -world y) */
    *ok = 1;
    return x - q[0];
}

/* A1: sample the line ahead, the distance growing with speed. */
float gt4_race_run_ai_look_ahead(const gt4_race_run *r, const gt4_ai_car *c)
{
    if (!c || !c->present)
        return 0.f;
    (void)r;
    return clampf(c->speed * 2.2f, 18.f, 90.f);
}

/* B1/B2: continuous offset across the road, toward the side with room. */
float gt4_race_run_ai_choose_lateral(gt4_ai_awareness *a, int i)
{
    gt4_ai_car *c;
    float side;
    if (!a || i < 0 || i >= a->n)
        return 0.f;
    c = &a->car[i];
    side = c->clear_r >= c->clear_l ? 1.f : -1.f;
    c->lateral_cmd = side * clampf((side > 0 ? c->clear_r : c->clear_l) - CAR_HALF_WIDTH,
                                   0.f, CLEAR_MAX - CAR_HALF_WIDTH);
    return c->lateral_cmd;
}

/* A2/A3: project each pair from the progress gap and closing rate, then the
   single decision. `aggression` is E1 (0..3). */
int gt4_race_run_ai_decide(gt4_ai_awareness *a, int i, int aggression)
{
    gt4_ai_car *c, *t = NULL;
    float floor_clear = 1.2f + .15f * (float)clampf((float)aggression, 0.f, 3.f);
    float side_clear;
    int decision = GT4_AI_CRUISE, reason = 0;
    float margin = CLEAR_MAX;
    if (!a || i < 0 || i >= a->n)
        return GT4_AI_CRUISE;
    c = &a->car[i];
    if (!c->present)
        return GT4_AI_CRUISE;
    if (c->ahead_id >= 0 && c->ahead_id < a->n)
        t = &a->car[c->ahead_id];
    c->look_ahead = gt4_race_run_ai_look_ahead(NULL, c);
    c->ttc = c->closing > .1f ? c->gap / c->closing : 99.f;
    side_clear = c->clear_l > c->clear_r ? c->clear_l : c->clear_r;
    margin = side_clear;
    if (t && c->gap < 60.f) {
        if (c->ahead_lapped) {
            /* A6: a lapped car is not a rival; pass it and continue. */
            decision = side_clear > floor_clear ? GT4_AI_OVERTAKE : GT4_AI_FOLLOW;
            reason = 5;
        } else if ((c->closing > .05f || c->gap < 25.f) && c->gap < 45.f) {
            if (side_clear > floor_clear) {
                decision = GT4_AI_OVERTAKE; /* B3: on the straight, before braking */
                reason = 1;
                margin = side_clear;
            } else {
                decision = GT4_AI_ABORT; /* B4/E3: no room, back out */
                reason = 2;
                margin = side_clear;
            }
        } else if (c->gap < 15.f) {
            decision = GT4_AI_FOLLOW; /* A5: tuck in behind */
            reason = 3;
            margin = c->gap;
        }
    } else if (c->behind_id >= 0 && c->behind_gap < 40.f && aggression >= 1 &&
               c->behind_closing > -.5f) {
        /* C1/C2: one move to cover the inside, then hold it. */
        decision = GT4_AI_DEFEND;
        reason = 4;
        margin = c->behind_gap;
    } else if (c->behind_id >= 0 && c->behind_gap < 8.f && c->behind_closing > 1.f) {
        /* A6: being lapped, let the faster car by. */
        decision = GT4_AI_LET_LAPPED_BY;
        reason = 6;
        margin = c->behind_gap;
    }
    c->decision = decision;
    c->reason = reason;
    c->margin = margin;
    gt4_race_run_ai_choose_lateral(a, i);
    return decision;
}

int gt4_race_run_ai_aware(gt4_race_run *r, gt4_ai_awareness *out, int aggression)
{
    uint32_t lines;
    float course;
    int n, pairs = 0;
    if (!r || !out)
        return 0;
    memset(out, 0, sizeof *out);
    n = gt4_race_run_cars(r) + gt4_race_run_phantom_count(r);
    if (n > MOON_MAX_CARS)
        n = MOON_MAX_CARS;
    out->n = n;
    lines = gt4_race_run_conductor(r) + CONDUCTOR_FIELD_LINES_U;
    course = gt4_race_run_course_length(r);
    if (!(course > 1.f))
        course = 1.f;
    for (int i = 0; i < n; i++) {
        gt4_ai_car *c = &out->car[i];
        uint32_t car = i < gt4_race_run_cars(r) ? gt4_race_run_car(r, i)
                                                : gt4_race_run_phantom_car(r, i - gt4_race_run_cars(r));
        int line_ok = 0;
        c->id = i;
        c->official = i < gt4_race_run_cars(r);
        c->car = car;
        c->present = car != 0;
        c->ahead_id = c->behind_id = -1;
        c->clear_l = c->clear_r = CLEAR_MAX;
        if (!car)
            continue;
        c->x = GT4_F32(car + CAR_POSITION);
        c->y = GT4_F32(car + CAR_POSITION + 8);
        c->z = -GT4_F32(car + CAR_POSITION + 4);
        c->speed = fabsf(GT4_F32(car + CAR_SPEED));
        c->heading = GT4_F32(car + CAR_BLOCK_HEADING);
        c->dist = GT4_F32(car + CAR_FIELD_COURSE_DISTANCE);
        c->line = (int)GT4_U8(car + CAR_FIELD_DRIVER_MODEL + 0x1c);
        c->progress = (float)(int16_t)GT4_U16(car + CAR_POSITION + CAR_BLOCK_LAP_COUNT) * course +
                      c->dist;
        c->lateral = line_lateral(lines, c->line, c->dist, c->x, &line_ok);
        if (!line_ok)
            c->lateral = 0.f;
        c->radius = c->grip = 0.f;
        {
            float rad = 0.f, grip = 0.f;
            if (gt4_ai_lab_corner(car + CAR_FIELD_DRIVER_MODEL, &rad, &grip)) {
                c->radius = rad;
                c->grip = grip;
            }
        }
    }
    /* The single pair pass: n*(n-1)/2. No allocation, no per-kind loops. */
    for (int i = 0; i < n; i++) {
        gt4_ai_car *a = &out->car[i];
        if (!a->present)
            continue;
        for (int j = i + 1; j < n; j++) {
            gt4_ai_car *b = &out->car[j];
            float dx, dz, d2, along, side, gap;
            int ahead, behind;
            if (!b->present)
                continue;
            pairs++;
            dx = b->x - a->x;
            dz = b->z - a->z;
            d2 = dx * dx + dz * dz;
            if (d2 < .25f)
                out->contact = 1;
            /* nearest ahead by course progress; the pair maths is symmetric */
            if (b->progress >= a->progress) {
                ahead = j;
                behind = i;
                gap = b->progress - a->progress;
            } else {
                ahead = i;
                behind = j;
                gap = a->progress - b->progress;
            }
            {
                gt4_ai_car *trail = &out->car[behind], *lead = &out->car[ahead];
                if (trail->ahead_id < 0 || gap < trail->gap) {
                    trail->ahead_id = ahead;
                    trail->gap = gap;
                    trail->ahead_lapped = gap > course * .75f;
                }
                if (lead->behind_id < 0 || gap < lead->behind_gap) {
                    lead->behind_id = behind;
                    lead->behind_gap = gap;
                }
            }
            /* lateral room in the followers' frame */
            along = dx * sinf(a->heading) + dz * cosf(a->heading);
            side = dx * cosf(a->heading) - dz * sinf(a->heading);
            if (along > -2.f && along < 30.f) {
                if (side > 0.f && side < CLEAR_MAX)
                    a->clear_r = fminf(a->clear_r, fmaxf(0.f, side - CAR_HALF_WIDTH));
                else if (side < 0.f && -side < CLEAR_MAX)
                    a->clear_l = fminf(a->clear_l, fmaxf(0.f, -side - CAR_HALF_WIDTH));
            }
            along = -dx * sinf(b->heading) - dz * cosf(b->heading);
            side = -dx * cosf(b->heading) + dz * sinf(b->heading);
            if (along > -2.f && along < 30.f) {
                if (side > 0.f && side < CLEAR_MAX)
                    b->clear_r = fminf(b->clear_r, fmaxf(0.f, side - CAR_HALF_WIDTH));
                else if (side < 0.f && -side < CLEAR_MAX)
                    b->clear_l = fminf(b->clear_l, fmaxf(0.f, -side - CAR_HALF_WIDTH));
            }
        }
    }
    out->pairs = pairs;
    for (int i = 0; i < n; i++) {
        gt4_ai_car *c = &out->car[i];
        if (!c->present)
            continue;
        if (c->ahead_id >= 0 && c->ahead_id < n)
            c->closing = c->speed - out->car[c->ahead_id].speed;
        if (c->behind_id >= 0 && c->behind_id < n)
            c->behind_closing = out->car[c->behind_id].speed - c->speed;
        gt4_race_run_ai_decide(out, i, aggression);
    }
    return n;
}
