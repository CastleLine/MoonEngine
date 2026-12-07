/* Per-frame AI craft: awareness -> decision -> intent/defend/abort writes.
   The HUD no longer drives any of this; it only draws. Feature mask per mode:
   EASY awareness+LET_LAPPED_BY, MEDIUM OVERTAKE, HARD 2-corner plan+ABORT,
   RUTHLESS +DEFEND/far vision/tighter floor. */
#include "car.h"
#include "race_run.h"
#include "fields_car.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int intent, target, plan_section, corners;
    int defend, threat, defend_lane, defend_base, defend_section;
    int last_pos, last_dec, hold_until;
} craft_car;
static craft_car craft[MOON_MAX_CARS];
static const gt4_race_run *craft_run;
static unsigned craft_count[5][6];
static unsigned craft_commits[5], craft_passes[5], craft_defends[5], craft_aborts[5];
static unsigned craft_contact[5];

int gt4_race_run_ai_mode(const gt4_race_run *r, int id)
{
    if (!r)
        return 0;
    if (gt4_race_run_ai_all_active(r))
        return gt4_race_run_ai_all_difficulty(r);
    if (id == 0 && gt4_race_run_ai_hero_difficulty(r) > 0)
        return gt4_race_run_ai_hero_difficulty(r);
    return gt4_race_run_ai_difficulty(r);
}

static const char *dec_name(int d)
{
    switch (d) {
    case GT4_AI_CRUISE: return "cruise";
    case GT4_AI_FOLLOW: return "follow";
    case GT4_AI_OVERTAKE: return "overtake";
    case GT4_AI_DEFEND: return "defend";
    case GT4_AI_ABORT: return "abort";
    case GT4_AI_LET_LAPPED_BY: return "let";
    default: return "?";
    }
}

void gt4_race_run_ai_craft(gt4_race_run *r)
{
    gt4_ai_awareness a;
    if (!r)
        return;
    if (gt4_race_run_ai_difficulty(r) <= 0 && !gt4_race_run_ai_all_active(r) && gt4_race_run_ai_hero_difficulty(r) <= 0)
        return;
    if (craft_run != r) {
        craft_run = r;
        memset(craft, 0, sizeof craft);
        memset(craft_count, 0, sizeof craft_count);
        memset(craft_commits, 0, sizeof craft_commits);
        memset(craft_passes, 0, sizeof craft_passes);
        memset(craft_defends, 0, sizeof craft_defends);
        memset(craft_aborts, 0, sizeof craft_aborts);
        memset(craft_contact, 0, sizeof craft_contact);
    }
    int field_mode = gt4_race_run_ai_all_active(r) ? gt4_race_run_ai_all_difficulty(r) : gt4_race_run_ai_difficulty(r);
    int aggr = field_mode > 0 ? field_mode - 1 : 0;
    int n = gt4_race_run_ai_aware(r, &a, aggr);
    unsigned frame = gt4_race_run_frames(r);
    if (!n)
        return;
    if (a.contact)
        craft_contact[field_mode]++;
    for (int i = 0; i < n; i++) {
        gt4_ai_car *c = &a.car[i];
        craft_car *s;
        uint32_t car;
        int id, mode, pos, sec;
        if (!c->present)
            continue;
        id = c->id;
        car = c->car;
        if (id < 0 || id >= MOON_MAX_CARS)
            continue;
        mode = gt4_race_run_ai_mode(r, id);
        if (mode <= 0)
            continue;
        if (id == 0 && !gt4_race_run_ai_lab_drive(r))
            continue; /* the normal player's car is not an AI rung */
        s = &craft[id];
        pos = (int)GT4_U8(car + CAR_FIELD_POSITION);
        sec = (int)GT4_U8(car + CAR_FIELD_DRIVER_MODEL + 0x1d);
        craft_count[mode][c->decision < 6 ? c->decision : 0]++;
        if (c->decision != s->last_dec) {
            s->last_dec = c->decision;
            if (getenv("MOON_AI_CRAFT_TRACE"))
                fprintf(stderr, "craft: car=%d dec=%s gap=%.1f clear=%.1f why=%s\n", id,
                        dec_name(c->decision), (double)c->gap,
                        (double)fmaxf(c->clear_l, c->clear_r),
                        c->decision == GT4_AI_OVERTAKE ? "pace-room" : "decision");
        }
        if (s->intent && pos > 0 && s->last_pos > 0 && pos < s->last_pos) {
            craft_passes[mode]++;
            s->hold_until = (int)frame + 240;
            gt4_race_run_ai_intent_clear(r, id);
            s->intent = 0;
        }
        if (s->intent && (a.contact || frame > (unsigned)s->hold_until + 600u ||
                          c->ahead_id != s->target)) {
            gt4_race_run_ai_intent_clear(r, id);
            gt4_ai_abort_pass(car);
            s->intent = 0;
            s->hold_until = (int)frame + (mode >= 4 ? 360 : 240);
            craft_aborts[mode]++;
            if (getenv("MOON_AI_CRAFT_TRACE"))
                fprintf(stderr, "craft abort: car=%d reason=%s\n", id,
                        a.contact ? "contact" : "target");
        }
        if (s->intent) {
            if (sec != s->plan_section) {
                s->plan_section = sec;
                if (--s->corners <= 0) {
                    gt4_race_run_ai_intent_clear(r, id);
                    gt4_ai_abort_pass(car);
                    s->intent = 0;
                    s->hold_until = (int)frame + (mode >= 4 ? 360 : 240);
                    craft_aborts[mode]++;
                }
            }
        } else if (frame >= (unsigned)(s->hold_until)) {
            float catch_t = c->closing > .1f ? c->gap / c->closing : 99.f;
            float floor_clear = mode >= 4 ? 1.5f : 1.2f;
            float side = fmaxf(c->clear_l, c->clear_r);
            if (mode == 1) {
                /* EASY acts only on LET_LAPPED_BY; no writes. */
            } else if (c->decision == GT4_AI_OVERTAKE && c->ahead_id >= 0 &&
                       c->ahead_id < n && catch_t < 2.5f && side >= floor_clear &&
                       (mode < 3 || side >= floor_clear + 1.5f)) {
                uint32_t tc = a.car[c->ahead_id].car;
                int rival = tc ? (int)GT4_U8(tc + CAR_PLAYER) : 0;
                gt4_race_run_ai_intent(r, id, rival);
                s->intent = 1;
                s->target = c->ahead_id;
                s->plan_section = sec;
                s->corners = mode >= 3 ? 2 : 1;
                s->hold_until = (int)frame + 240;
                craft_commits[mode]++;
                if (getenv("MOON_AI_CRAFT_TRACE"))
                    fprintf(stderr, "craft intent: car=%d rival=%d gap=%.1f mode=%d\n", id,
                            rival, (double)c->gap, mode);
            } else if (mode >= 3 && c->decision == GT4_AI_ABORT) {
                gt4_ai_abort_pass(car);
                s->hold_until = (int)frame + (mode >= 4 ? 360 : 240);
                craft_aborts[mode]++;
                if (getenv("MOON_AI_CRAFT_TRACE"))
                    fprintf(stderr, "craft abort: car=%d reason=room\n", id);
            }
            if (mode >= 4 && c->behind_id >= 0 && c->behind_gap < 80.f &&
                c->behind_closing > .1f && c->behind_gap / c->behind_closing < 1.2f) {
                int kind = (int)GT4_U8(car + CAR_FIELD_DRIVER_MODEL + 0x1f);
                int cur = (int)GT4_U8(car + CAR_FIELD_DRIVER_MODEL + 0x1c);
                int inside = kind == 1 ? 1 : kind == 2 ? 2 : (cur == 1 ? 1 : 2);
                if (!s->defend) {
                    s->defend = 1;
                    s->threat = c->behind_id;
                    s->defend_lane = inside;
                    s->defend_base = cur;
                    s->defend_section = sec;
                    gt4_race_run_ai_defend(r, id, inside);
                    craft_defends[mode]++;
                    if (getenv("MOON_AI_CRAFT_TRACE"))
                        fprintf(stderr, "craft defend: car=%d threat=%d state=cover\n", id,
                                c->behind_id);
                }
            }
        }
        if (s->defend) {
            if (a.contact || c->behind_id != s->threat || c->behind_gap > 40.f ||
                sec != s->defend_section) {
                gt4_race_run_ai_defend_release(r, id, s->defend_base);
                s->defend = 0;
                if (getenv("MOON_AI_CRAFT_TRACE"))
                    fprintf(stderr, "craft defend: car=%d state=release\n", id);
            }
        }
        s->last_pos = pos;
    }
    if (frame && frame % 3600u == 0u) {
        int m = field_mode;
        fprintf(stderr,
                "craft report mode=%d dec[%u,%u,%u,%u,%u,%u] commits=%u passes=%u defends=%u "
                "aborts=%u contact=%u\n",
                m, craft_count[m][0], craft_count[m][1], craft_count[m][2], craft_count[m][3],
                craft_count[m][4], craft_count[m][5], craft_commits[m], craft_passes[m],
                craft_defends[m], craft_aborts[m], craft_contact[m]);
    }
}
