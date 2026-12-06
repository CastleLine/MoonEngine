#include "race_hud_oil.h"
/* the display's car icon (RaceDisplay +0x2D14): func_003A6678 draws the
   car's 96x64 picture (func_004997B0 2, 0x60, 0x40), CarIconMaker's first
   per car (00393B70: 00393D20 mode 0, in perspective from the front
   three-quarter), not the results' 64x32 side view (mode 1) */
static void hud_icon(void *user, int car, float x, float y, float w, float h, float opacity)
{
    race_game *g = user;
    race_view_draw_icon_front_alpha(g->view, car, x, y, w, h, opacity);
}

static int prepare_hud(race_game *g)
{
    /* Headless simulation tests have no renderer to receive font textures. */
#ifndef __SWITCH__
    if (!plat_sdl_window())
        return 1;
#endif
    if (g->split)
        return 1;
    if (!g->hud)
        g->hud = race_hud_open(g->vol);
    race_hud_set_icon(g->hud, hud_icon, g);
    if (g->hud_course[0]) {
        race_hud_set_course(g->hud, g->hud_course);
        g->hud_course[0] = 0;
    }
    return race_hud_prepare_next_font(g->hud);
}

static void draw_icon(void *user, int car, float x, float y, float w, float h,
                      const uint8_t color[4])
{
    race_game *g = user;
    (void)color;
    race_view_draw_icon(g->view, car, x, y, w, h);
}

static void draw_license_screen(void *user, float x, float y, float w, float h)
{
    race_game *g = user;
    int32_t state;
    uint32_t time;
    if (!race_game_license_result(g, &state, &time) || state > 0 || !g->license_screen)
        return;
    /* 0033F2E8 consumes the previous callback's Scene parameters;
       003E0E38 then multiplies Result+568 by .98 and publishes for next
       frame. LUT is cached by the GPU; no readback or image allocation. */
    int options[4];
    float parameters[6];
    uint8_t mix[3][3];
    race_pause_display_options(options);
    gt4_license_image_options(options, parameters);
    if (!g->license_image_valid || memcmp(options, g->license_image_options, sizeof options)) {
        gt4_license_image_lut(parameters, g->license_image_lut);
        memcpy(g->license_image_options, options, sizeof options);
        g->license_image_valid = 1;
    }
    gt4_license_image_mix(parameters[5] * g->license_saturation, mix);
    if (g->license_image_active)
        video_license_image(g->license_screen, x, y, w, h, g->license_image_lut, mix);
    else {
        const uint8_t white[4] = {255, 255, 255, 255};
        plat_draw_quad(g->license_screen, x, y, w, h, 0, 1, 1, 0, white);
    }
    g->license_image_active = 1;
    g->license_saturation = gt4_license_image_decay(g->license_saturation);
}

#include "race_game_result_assets.inc"

/* the pause menu over the race or the replay */
static void draw_pause(race_game *g, double dt)
{
    if (!g->pause)
        return;
    race_pause_update(g->pause, dt);
    race_pause_draw(g->pause);
    int state = race_pause_state(g->pause);
    if (state == RACE_PAUSE_EXIT)
        g->quit = 1;
    if (state != RACE_PAUSE_OPEN) {
        race_pause_close(g->pause);
        g->pause = NULL;
        race_audio_pause(g->audio, 0);
    }
    if (state == RACE_PAUSE_RETRY) {
        g->retry_requested = 1; /* app owns the loading transition, as on Start */
    }
}

/* over the replay: the plate a while after a button, the hold */
static void replay_overlay(race_game *g)
{
    if (g->label && g->label_v > 0) {
        race_hud_draw_replay(g->hud, g->label, g->label_v, 0);
    }
    if (g->held)
        race_hud_draw_simple_pause(g->hud);
}

#include "race_game_results.inc"

static void split_hud(race_game *g, double dt)
{
    for (int i = 0; i < 2; i++) {
        race_hud **h = i ? &g->hud_2p : &g->hud;
        if (!*h) {
            *h = race_hud_open(g->vol);
            race_hud_set_course(*h, g->last_course);
        }
        gt4_race_hud r;
        race_hud_state s = {0};
        if (!*h || !gt4_race_run_hud(g->run, i, &r))
            continue;
        s.display_hidden = ~menu_race_display_flags(NULL);
        s.rank = r.rank;
        s.cars = 2;
        s.map_cars = 2;
        s.lap = r.lap;
        s.laps = r.laps;
        s.lap_time = r.lap_time;
        s.best_lap = r.best_lap;
        s.last_lap = r.last_lap;
        s.speed = r.speed;
        s.rpm = r.rpm;
        s.gear = r.gear;
        s.suggested_gear = r.suggested_gear;
        s.suggested_gear_flash = r.suggested_gear_flash;
        s.throttle = r.throttle;
        s.brake = r.brake;
        s.replay = g->replaying;
        s.side_g = r.side_g;
        s.shift_lamp = r.shift_lamp;
        s.fuel = r.fuel;
        s.fuel_cap = r.fuel_cap;
        s.has_boost = r.has_boost;
        s.boost = r.boost;
        memcpy(s.tire_rgb, r.tire_rgb, sizeof s.tire_rgb);
        s.rev_limit = r.rev_limit;
        {
            uint32_t car = gt4_race_run_car(g->run, i);
            s.oil_sign = race_hud_oil_sign_settings(GT4_F32(car + CAR_ENGINE_WEAR + 8),
                                           GT4_F32(0x00620340u), GT4_U8(0x00620DA4u),
                                           GT4_U8(0x00620DB0u));
        }
        s.aid = r.aid;
        s.brake_lock = r.brake_lock;
        s.driving = r.driving;
        s.start_frames = r.start_frames;
        s.count_frames = r.count_frames;
        s.rolling = r.rolling;
        s.start_seconds = r.start_seconds;
        s.intro_elapsed = r.intro_elapsed;
        s.finished = r.finished;
        s.speed_scale = (float)(r.speed_steps * (g->unit == 1 ? 50 : 80));
        s.tacho_scale = r.tacho_scale;
        s.odometer = r.odometer;
        s.unit = g->unit;
        s.signal = r.signal;
        /* 003A2360 mode 8: dedicated horizontal Battle2P layout. */
        s.split = 1;
        s.player = i;
        s.panel = 0;
        for (int j = 0; j < s.cars && j < MOON_MAX_CARS; j++)
            s.map_show[j] = gt4_race_run_xy(g->run, j, &s.map_x[j], &s.map_y[j]);
        plat_video_set_view(640, 448);
        video_ui_panel(i * 224.f, 224);
        race_hud_draw(*h, &s, g->pause ? 0.f : (float)dt);
        video_ui_panel(0, 0);
    }
    plat_video_set_view(640, 448);
    /* Keep each driver's view until both original finish flags are set.
       A: Battle2P result activation ordering still needs a world oracle. */
    if (!g->replaying && gt4_race_run_finished(g->run) && GT4_U8(player_2p + 0x5b6))
        draw_result(g, 2, dt);
    draw_pause(g, dt);
}

/* A dark rounded-ish box: two crossed rectangles give the corners a
   chamfer without a texture. */
static void lab_round_rect(float x, float y, float w, float h, const uint8_t c[4])
{
    const float r = 8.f;
    plat_draw_quad(NULL, x + r, y, w - 2 * r, h, 0, 0, 1, 1, c);
    plat_draw_quad(NULL, x, y + r, w, h - 2 * r, 0, 0, 1, 1, c);
}

static void lab_fit(race_hud *h, const char *spec, const char *s, float maxw, char *out,
                    size_t n)
{
    size_t len = strlen(s);
    if (len >= n)
        len = n - 1;
    while (len > 0) {
        memcpy(out, s, len);
        out[len] = 0;
        if (race_hud_text_width(h, spec, out) <= maxw)
            return;
        len--;
    }
    out[0] = 0;
}

static void lab_draw_cursor(float x, float y)
{
    static const uint8_t black[4] = {0, 0, 0, 255};
    static const uint8_t white[4] = {255, 255, 255, 255};
    plat_draw_quad(NULL, x - 10.f, y - 1.5f, 20.f, 3.f, 0, 0, 1, 1, black);
    plat_draw_quad(NULL, x - 1.5f, y - 10.f, 3.f, 20.f, 0, 0, 1, 1, black);
    plat_draw_quad(NULL, x - 8.f, y - .5f, 16.f, 1.f, 0, 0, 1, 1, white);
    plat_draw_quad(NULL, x - .5f, y - 8.f, 1.f, 16.f, 0, 0, 1, 1, white);
}

/* The lab menu. The list names are the disc's own labels; the geometry
   comes from lab_layout_get(), the same table the mouse hit test reads. */
static void draw_lab_panel(race_game *g)
{
    static const char *const mode[5] = {"vanilla", "easy", "medium", "hard", "ruthless"};
    static const char *const label[LAB_ROWS] = {"TRACK", "CAR", "HERO", "OPPONENTS", "MODE",
                                                "AGGRESSION", "PHANTOMS", "CALC LOG", "ACT LOG"};
    static const uint8_t border[4] = {92, 120, 156, 255};
    static const uint8_t panel[4] = {12, 16, 24, 238};
    static const uint8_t hover[4] = {44, 74, 112, 245};
    static const uint8_t btn[4] = {34, 44, 62, 255};
    static const uint8_t btn_hot[4] = {70, 112, 168, 255};
    static const uint8_t white[4] = {255, 255, 255, 255};
    static const uint8_t dim[4] = {186, 216, 232, 255};
    const char *value[LAB_ROWS];
    char fit[LAB_ROWS][64], num[32];
    lab_layout l;
    if (!g || !g->lab_panel || !g->hud)
        return;
    race_lab_lists_load(g);
    lab_layout_get(&l);
    value[0] = g->lab_track >= 0 && g->lab_track < g->lab_track_count
                   ? g->lab_tracks[g->lab_track]
                   : "-";
    value[1] = g->lab_car >= 0 && g->lab_car < g->lab_car_count ? g->lab_cars[g->lab_car] : "-";
    value[2] = mode[g->lab_hero >= 0 && g->lab_hero < 5 ? g->lab_hero : 0];
    value[3] = mode[g->lab_opponents >= 0 && g->lab_opponents < 5 ? g->lab_opponents : 0];
    value[4] = mode[g->lab_mode >= 0 && g->lab_mode < 5 ? g->lab_mode : 0];
    snprintf(num, sizeof num, "%d", g->lab_aggression);
    value[5] = num;
    if (g->lab_opponents == 0) {
        value[6] = "0  (vanilla)";
    } else {
        snprintf(num, sizeof num, "%d", g->lab_phantoms);
        value[6] = num;
    }
    value[7] = g->lab_calc_on ? "on" : "off";
    value[8] = g->lab_act_on ? "on" : "off";
    /* border, then the dark body inset by 2 */
    lab_round_rect(l.x, l.y, l.w, l.h, border);
    lab_round_rect(l.x + 2.f, l.y + 2.f, l.w - 4.f, l.h - 4.f, panel);
    race_hud_text(g->hud, "hm_16#1*105,105", l.x + l.w * .5f, l.y + 14.f, 0xf, white, "AI LAB");
    race_hud_text(g->hud, "hm_16#1*72,72", l.x + l.w * .5f, l.y + 28.f, 0xf, dim,
                  "Tab close   Enter apply");
    for (int i = 0; i < LAB_ROWS; i++) {
        float top = l.row_top[i], mid = top + l.row_h * .5f;
        int greyed = i == 6 && g->lab_opponents == 0;
        if (i == g->lab_row)
            lab_round_rect(l.x + 8.f, top + 1.f, l.w - 16.f, l.row_h - 2.f, hover);
        race_hud_text(g->hud, "hm_16#1*72,72", l.x + 12.f, mid, 0xc, greyed ? dim : white,
                      label[i]);
        float lw = race_hud_text_width(g->hud, "hm_16#1*72,72", label[i]);
        float start = l.x + 18.f + lw + 12.f, end = l.arrow_l - 10.f;
        if (start > end)
            start = end;
        lab_fit(g->hud, "hm_16#1*72,72", value[i], end - start, fit[i], sizeof fit[i]);
        race_hud_text(g->hud, "hm_16#1*72,72", (start + end) * .5f, mid, 0xf,
                      (i == g->lab_row || !greyed) ? (i == g->lab_row ? white : dim) : dim,
                      fit[i]);
        race_hud_text(g->hud, "hm_16#1*72,72", l.arrow_l + l.arrow_w * .5f, mid, 0xf,
                      greyed ? dim : white, "<");
        race_hud_text(g->hud, "hm_16#1*72,72", l.arrow_r + l.arrow_w * .5f, mid, 0xf,
                      greyed ? dim : white, ">");
    }
    lab_round_rect(l.apply_x, l.apply_y, l.apply_w, l.apply_h,
                   g->lab_button == 0 ? btn_hot : btn);
    race_hud_text(g->hud, "hm_16#1*66,66", l.apply_x + l.apply_w * .5f,
                  l.apply_y + l.apply_h * .5f, 0xf, white, "APPLY + RESTART");
    lab_round_rect(l.close_x, l.close_y, l.close_w, l.close_h,
                   g->lab_button == 1 ? btn_hot : btn);
    race_hud_text(g->hud, "hm_16#1*66,66", l.close_x + l.close_w * .5f,
                  l.close_y + l.close_h * .5f, 0xf, white, "CLOSE");
    if (g->lab_mouse_seen)
        lab_draw_cursor(g->lab_mouse_x, g->lab_mouse_y);
}

/* --ai-lab's ACT log: the words, newest at the bottom, emitted only when the
   decision actually changes. */
static void lab_act_add(race_game *g, const char *text)
{
    int i;
    if (!g || !text)
        return;
    if (g->lab_act_n > 0) {
        int last = (g->lab_act_head + 4) % 5;
        if (strcmp(g->lab_act[last].text, text) == 0) {
            g->lab_act[last].alpha = 1.f;
            return;
        }
    }
    i = g->lab_act_head;
    snprintf(g->lab_act[i].text, sizeof g->lab_act[i].text, "%s", text);
    g->lab_act[i].alpha = 1.f;
    g->lab_act_head = (i + 1) % 5;
    if (g->lab_act_n < 5)
        g->lab_act_n++;
    if (getenv("MOON_AI_LAB_TRACE"))
        fprintf(stderr, "ai act: %s\n", text);
}

static const gt4_race_run *g_lab_aware_run;
static gt4_ai_awareness g_lab_aware;

/* Turn this frame's decisions into words. Every car is considered so the
   field-wide mode reads the same for officials and phantoms; the ring keeps
   the last five lines no matter how large the field is. */
static void lab_act_from_aware(race_game *g)
{
    int n = g_lab_aware.n;
    for (int i = 0; i < n; i++) {
        const gt4_ai_car *c = &g_lab_aware.car[i];
        int prev, prev_target;
        char text[128];
        if (!c->present)
            continue;
        prev = g->lab_ai_prev_decision[i];
        prev_target = g->lab_ai_prev_target[i];
        if (c->ahead_id != prev_target && c->ahead_id >= 0) {
            snprintf(text, sizeof text, "see car %d ahead (gap %.0fm)", c->ahead_id, c->gap);
            lab_act_add(g, text);
        }
        if (c->decision != prev) {
            const char *side = c->lateral_cmd >= 0.f ? "right" : "left";
            if (c->decision >= 0 && c->decision < 6)
                g->lab_act_count[c->decision]++;
            switch (c->decision) {
            case GT4_AI_OVERTAKE:
                snprintf(text, sizeof text, "car %d: predict car %d closing %.0f km/h", c->id,
                         c->ahead_id, c->closing * 3.6f);
                lab_act_add(g, text);
                snprintf(text, sizeof text, "car %d: OVERTAKE decided: %s side, clear %.1fm",
                         c->id, side, c->margin);
                lab_act_add(g, text);
                snprintf(text, sizeof text, "car %d: committed before braking zone", c->id);
                lab_act_add(g, text);
                break;
            case GT4_AI_DEFEND:
                snprintf(text, sizeof text, "car %d: DEFEND: covering inside, one move", c->id);
                lab_act_add(g, text);
                break;
            case GT4_AI_ABORT:
                snprintf(text, sizeof text, "car %d: ABORT pass: clearance %.1fm < floor", c->id,
                         c->margin);
                lab_act_add(g, text);
                break;
            case GT4_AI_FOLLOW:
                snprintf(text, sizeof text, "car %d: FOLLOW car %d (gap %.0fm)", c->id,
                         c->ahead_id, c->gap);
                lab_act_add(g, text);
                break;
            case GT4_AI_LET_LAPPED_BY:
                snprintf(text, sizeof text, "car %d: LET LAPPED BY car %d", c->id, c->behind_id);
                lab_act_add(g, text);
                break;
            default:
                break;
            }
        }
        g->lab_ai_prev_decision[i] = c->decision;
        g->lab_ai_prev_target[i] = c->ahead_id;
    }
}

/* Both lab panels: one column, 248 px wide, 12 px rows, smaller font. */
#define LAB_LOG_LINE_H 11.f
#define LAB_LOG_PANEL_W 228.f
#define LAB_CALC_PANEL_H (5.f * LAB_LOG_LINE_H + 6.f)
#define LAB_ACT_PANEL_H (5.f * LAB_LOG_LINE_H + 6.f)
#define LAB_ACT_Y (64.f + LAB_CALC_PANEL_H + 6.f)

/* --ai-lab's CALC panel: the live formulas with this frame's numbers in
   them, five lines, ASCII only, each at most 50 characters. */
static void draw_lab_calc(race_game *g, double dt)
{
    static const uint8_t panel[4] = {0, 0, 0, 140};
    static const uint8_t bright[4] = {230, 255, 240, 255};
    const gt4_ai_car *c;
    float mu, accel, v, brake_at, ttc, gap, closing, floor, side, lat, look, steer;
    char line[5][64];
    int watch = watched_car(g), emit;
    (void)dt;
    if (!g || !g->ai_lab || !g->run || !g->hud || g->split || !g->lab_calc_on)
        return;
    if (g->lab_panel)
        return;
    if (watch < 0 || watch >= g_lab_aware.n)
        return;
    c = &g_lab_aware.car[watch];
    if (!c->present)
        return;
    accel = c->grip > .01f ? c->grip : 9.81f;
    mu = accel / 9.81f;
    v = c->radius > .1f ? sqrtf(mu * 9.81f * c->radius) : 0.f;
    brake_at = mu > .001f ? v * v / (2.f * mu * 9.81f) : 0.f;
    gap = c->gap;
    closing = c->closing;
    ttc = closing > .005f ? gap / closing : -1.f;
    floor = 1.2f + .15f * (float)g->lab_aggression;
    side = c->lateral_cmd >= 0.f ? c->clear_r : c->clear_l;
    lat = side - floor;
    if (lat < 0.f)
        lat = 0.f;
    look = c->look_ahead > 1.f ? c->look_ahead : fminf(fmaxf(c->speed * 2.2f, 18.f), 90.f);
    steer = look > .01f ? atan2f(lat, look) : 0.f;
    snprintf(line[0], sizeof line[0], "v=sqrt(mu*g*R)=sqrt(%.2f*9.81*%.0f)=%.1f m/s", mu,
             c->radius, v);
    snprintf(line[1], sizeof line[1], "brake=v^2/(2*mu*g)=%.1f^2/%.1f=%.0f m", v,
             2.f * mu * 9.81f, brake_at);
    if (ttc >= 0.f)
        snprintf(line[2], sizeof line[2], "ttc=gap/closing=%.1f/%.2f=%.0f s", gap, closing, ttc);
    else
        snprintf(line[2], sizeof line[2], "ttc=gap/closing=%.1f/%.2f=inf s", gap, closing);
    snprintf(line[3], sizeof line[3], "lat=clear-floor=%.2f-%.2f=%.2f m", side, floor, lat);
    snprintf(line[4], sizeof line[4], "steer=atan2(lat,look)=atan2(%.2f,%.0f)=%.2f rad", lat,
             look, steer);
    for (int i = 0; i < 5; i++)
        if (strlen(line[i]) > 50)
            line[i][50] = 0;
    emit = (g->lab_log_frame % 60) == 0;
    g->lab_log_frame++;
    if (emit && getenv("MOON_AI_LAB_TRACE"))
        for (int i = 0; i < 5; i++)
            fprintf(stderr, "ai calc: %s\n", line[i]);
    plat_draw_quad(NULL, 6.f, 64.f, LAB_LOG_PANEL_W, LAB_CALC_PANEL_H, 0, 0, 1, 1, panel);
    for (int i = 0; i < 5; i++) {
        uint8_t col[4] = {bright[0], bright[1], bright[2], 255};
        race_hud_text(g->hud, "hm_16#1*70,70", 10.f, 67.f + (float)i * LAB_LOG_LINE_H, 4, col,
                      line[i]);
    }
}

static void draw_lab_act(race_game *g, double dt)
{
    static const uint8_t panel[4] = {0, 0, 0, 140};
    static const uint8_t bright[4] = {220, 236, 255, 255};
    float x = 6.f, y0 = LAB_ACT_Y;
    if (!g || !g->ai_lab || !g->hud || g->split || !g->lab_act_on || g->lab_panel)
        return;
    for (int i = 0; i < 5; i++)
        if (g->lab_act[i].alpha > 0.f)
            g->lab_act[i].alpha = fmaxf(.45f, g->lab_act[i].alpha - (float)dt * .18f);
    if (g->lab_act_n > 0)
        plat_draw_quad(NULL, x, y0, LAB_LOG_PANEL_W, LAB_ACT_PANEL_H, 0, 0, 1, 1, panel);
    for (int k = 0; k < g->lab_act_n; k++) {
        int i = (g->lab_act_head - g->lab_act_n + k + 5) % 5;
        uint8_t col[4] = {bright[0], bright[1], bright[2],
                          (uint8_t)(255.f * g->lab_act[i].alpha)};
        race_hud_text(g->hud, "hm_16#1*66,66", x + 4.f, y0 + 3.f + (float)k * LAB_LOG_LINE_H, 4, col,
                      g->lab_act[i].text);
    }
}

/* Forward intent trails: top camera only. Eight segments from 1.5 m ahead
   to one second of travel, following ai_predict's direction and the chosen
   lateral offset. Dash 2 on / 1 off, 2.5 px wide, coloured by decision. */
#define INTENT_SEGMENTS 8
static void intent_colour(int decision, uint8_t c[4])
{
    switch (decision) {
    case GT4_AI_OVERTAKE:
        c[0] = 40; c[1] = 230; c[2] = 80; break; /* green */
    case GT4_AI_ABORT:
        c[0] = 235; c[1] = 60; c[2] = 60; break; /* red */
    case GT4_AI_DEFEND:
        c[0] = 70; c[1] = 145; c[2] = 255; break; /* blue */
    case GT4_AI_FOLLOW:
        c[0] = 245; c[1] = 220; c[2] = 55; break; /* yellow */
    default:
        c[0] = 245; c[1] = 245; c[2] = 245; break; /* cruise / let */
    }
    c[3] = 255;
}

static void intent_band_quad(const float p0[2], const float p1[2], float w0, float w1,
                             const uint8_t c[4])
{
    float dx = p1[0] - p0[0], dy = p1[1] - p0[1];
    float len = sqrtf(dx * dx + dy * dy), nx, ny;
    float q[4][2];
    if (len < .01f)
        return;
    nx = -dy / len;
    ny = dx / len;
    q[0][0] = p0[0] + nx * w0 * .5f;
    q[0][1] = p0[1] + ny * w0 * .5f;
    q[1][0] = p0[0] - nx * w0 * .5f;
    q[1][1] = p0[1] - ny * w0 * .5f;
    q[2][0] = p1[0] - nx * w1 * .5f;
    q[2][1] = p1[1] - ny * w1 * .5f;
    q[3][0] = p1[0] + nx * w1 * .5f;
    q[3][1] = p1[1] + ny * w1 * .5f;
    plat_draw_solid_quad(q, c);
}

static void draw_intent_trails(race_game *g)
{
    enum { INTENT_POINTS = 30 };
    static unsigned last_sec = ~0u, last_ribbon_sec = ~0u;
    static const gt4_race_run *sm_run;
    static float sm_f[MOON_MAX_CARS], sm_s[MOON_MAX_CARS];
    static float sm_px[MOON_MAX_CARS], sm_py[MOON_MAX_CARS];
    static int sm_ok[MOON_MAX_CARS], sm_scr[MOON_MAX_CARS];
    static float sm_max, sm_sum, sm_avg30;
    static int sm_n;
    int trails = 0, count[6] = {0};
    unsigned sec;
    if (!g || !g->run || !g->view || g->ai_lab_view != AI_LAB_TOP_VIEW)
        return;
    sec = gt4_race_run_frames(g->run) / 60u;
    if (sm_run != g->run) {
        sm_run = g->run;
        for (int i = 0; i < MOON_MAX_CARS; i++)
            sm_ok[i] = sm_scr[i] = 0;
        sm_max = sm_sum = sm_avg30 = 0.f;
        sm_n = 0;
    }
    for (int i = 0; i < g_lab_aware.n; i++) {
        const gt4_ai_car *c = &g_lab_aware.car[i];
        float dx, dz, dist, ux, uz, len = 0.f, ex = 0.f, ez = 0.f;
        float sx, sz, pts[INTENT_POINTS][2];
        int ok[INTENT_POINTS] = {0}, drawn = 0, end_ok = 0, off = 0;
        float end_px = -1.f, end_py = -1.f, start_px = 0.f, start_py = 0.f;
        float raw_len = 0.f, smooth_len = 0.f, step_px = 0.f;
        float spx = 0.f, spy = 0.f;
        uint8_t col[4];
        if (!c->present)
            continue;
        if (!isfinite(c->pred_x) || !isfinite(c->pred_z))
            continue;
        dx = c->pred_x - c->x;
        dz = c->pred_z - c->z;
        dist = sqrtf(dx * dx + dz * dz);
        if (dist < .1f)
            continue;
        ux = dx / dist;
        uz = dz / dist;
        /* Start at the nose, not under the body. */
        sx = c->x + sinf(c->heading) * 1.2f;
        sz = c->z + cosf(c->heading) * 1.2f;
        /* 15 m first, 8 m retry if that clipped end is outside. */
        for (int attempt = 0; attempt < 2 && !end_ok; attempt++) {
            float try_len = attempt ? 8.f : fminf(dist, 15.f);
            float wx = c->x + ux * try_len;
            float wz = c->z + uz * try_len;
            float px, py, dep;
            if (try_len < 1.f)
                break;
            if (!race_view_world_to_screen(g->view, (float[3]){wx, c->y + .4f, wz}, &px, &py,
                                           &dep))
                continue;
            if (px < 0.f || px >= 640.f || py < 0.f || py >= 448.f)
                continue;
            len = try_len;
            ex = wx;
            ez = wz;
            end_px = px;
            end_py = py;
            end_ok = 1;
        }
        if (!end_ok)
            continue;
        {
            int id = c->id;
            float raw_ex = ex, raw_ez = ez;
            float sdep, step = 0.f;
            int sok, snapped = 0;
            if (id < 0 || id >= MOON_MAX_CARS)
                continue;
            {
                /* Store the end point in the car's own frame so car motion and
                   yaw do not enter the smoothing; only predictor jitter does. */
                float fx = sinf(c->heading), fz = cosf(c->heading);
                float rx = cosf(c->heading), rz = -sinf(c->heading);
                float rf = (raw_ex - c->x) * fx + (raw_ez - c->z) * fz;
                float rs = (raw_ex - c->x) * rx + (raw_ez - c->z) * rz;
                if (!sm_ok[id]) {
                    sm_f[id] = rf;
                    sm_s[id] = rs;
                    sm_ok[id] = 1;
                } else {
                    float ddf = rf - sm_f[id], dds = rs - sm_s[id];
                    float dd = sqrtf(ddf * ddf + dds * dds);
                    if (dd > 25.f) {
                        sm_f[id] = rf; /* car switch or teleport */
                        sm_s[id] = rs;
                        snapped = 1;
                    } else {
                        sm_f[id] += ddf * .25f;
                        sm_s[id] += dds * .25f;
                    }
                }
                ex = c->x + fx * sm_f[id] + rx * sm_s[id];
                ez = c->z + fz * sm_f[id] + rz * sm_s[id];
            }
            sok = race_view_world_to_screen(g->view, (float[3]){ex, c->y + .4f, ez}, &spx, &spy,
                                            &sdep) &&
                  spx >= 0.f && spx < 640.f && spy >= 0.f && spy < 448.f;
            if (!sok) {
                float fx = sinf(c->heading), fz = cosf(c->heading);
                float rx = cosf(c->heading), rz = -sinf(c->heading);
                sm_f[id] = (raw_ex - c->x) * fx + (raw_ez - c->z) * fz;
                sm_s[id] = (raw_ex - c->x) * rx + (raw_ez - c->z) * rz;
                ex = raw_ex;
                ez = raw_ez;
                spx = end_px;
                spy = end_py;
                snapped = 1;
            }
            smooth_len = sqrtf((ex - c->x) * (ex - c->x) + (ez - c->z) * (ez - c->z));
            if (sm_scr[id]) {
                /* slew-limit the drawn tip to 1.8 px a frame; the stored world
                   point keeps its 0.25 smoothing for the length/next frame */
                float ddx = spx - sm_px[id], ddy = spy - sm_py[id];
                float dd = sqrtf(ddx * ddx + ddy * ddy);
                if (dd > 1.8f) {
                    spx = sm_px[id] + ddx / dd * 1.8f;
                    spy = sm_py[id] + ddy / dd * 1.8f;
                }
            }
            if (sm_scr[id]) {
                float sdx = spx - sm_px[id], sdy = spy - sm_py[id];
                if (snapped) {
                    /* a teleport/edge snap is not frame-to-frame jitter */
                    sm_sum = 0.f;
                    sm_n = 0;
                    step = 0.f;
                } else {
                    step = sqrtf(sdx * sdx + sdy * sdy);
                    if (step > sm_max)
                        sm_max = step;
                    sm_sum += step;
                    if (++sm_n >= 30) {
                        sm_avg30 = sm_sum / (float)sm_n;
                        sm_sum = 0.f;
                        sm_n = 0;
                    }
                }
            }
            sm_px[id] = spx;
            sm_py[id] = spy;
            sm_scr[id] = 1;
            raw_len = len;
            step_px = step;
        }
        {
            float nsx, nsy, ndep;
            if (!race_view_world_to_screen(g->view, (float[3]){sx, c->y + .4f, sz}, &nsx, &nsy,
                                           &ndep) ||
                nsx < 0.f || nsx >= 640.f || nsy < 0.f || nsy >= 448.f)
                continue;
            start_px = nsx;
            start_py = nsy;
            for (int k = 0; k < INTENT_POINTS; k++) {
                float t = (float)k / (float)(INTENT_POINTS - 1);
                pts[k][0] = nsx + (spx - nsx) * t;
                pts[k][1] = nsy + (spy - nsy) * t;
                ok[k] = 1;
            }
            off = 0;
        }
        if (off > INTENT_POINTS / 2)
            continue;
        intent_colour(c->decision, col);
        for (int k = 0; k < INTENT_POINTS - 1; k++) {
            float b0, b1;
            uint8_t band[4], core[4];
            if (!ok[k] || !ok[k + 1])
                continue;
            b0 = 16.f - 10.f * (float)k / (float)(INTENT_POINTS - 1);
            b1 = 16.f - 10.f * (float)(k + 1) / (float)(INTENT_POINTS - 1);
            band[0] = col[0];
            band[1] = col[1];
            band[2] = col[2];
            band[3] = 110;
            core[0] = col[0];
            core[1] = col[1];
            core[2] = col[2];
            core[3] = 210;
            intent_band_quad(pts[k], pts[k + 1], b0, b1, band);
            intent_band_quad(pts[k], pts[k + 1], b0 * .4f, b1 * .4f, core);
            drawn = 1;
        }
        {
            int last = INTENT_POINTS - 1;
            if (ok[last] && ok[last - 1]) {
                float dx = pts[last][0] - pts[last - 1][0];
                float dy = pts[last][1] - pts[last - 1][1];
                float len = sqrtf(dx * dx + dy * dy);
                uint8_t arrow[4] = {col[0], col[1], col[2], 230};
                if (len > .01f) {
                    float ux = dx / len, uy = dy / len;
                    float bx = pts[last][0] - ux * 18.f;
                    float by = pts[last][1] - uy * 18.f;
                    float nx = -uy * 7.f, ny = ux * 7.f;
                    float q[4][2] = {{pts[last][0], pts[last][1]},
                                     {bx + nx, by + ny},
                                     {bx - nx, by - ny},
                                     {pts[last][0], pts[last][1]}};
                    plat_draw_solid_quad(q, arrow);
                    drawn = 1;
                }
            }
        }
        if (drawn) {
            trails++;
            if (c->decision >= 0 && c->decision < 6)
                count[c->decision]++;
            if (getenv("MOON_AI_LAB_TRACE") && sec != last_ribbon_sec) {
                last_ribbon_sec = sec;
                fprintf(stderr,
                        "ai intent band: w0=%.1f w1=%.1f core=%.1f alpha=%d len_m=%.1f\n",
                        16.f, 16.f - 10.f / (float)(INTENT_POINTS - 1), 6.4f, 110, len);
                fprintf(stderr,
                        "ai intent smooth: car=%d raw_len=%.1f smooth_len=%.1f step_px=%.2f\n",
                        c->id, raw_len, smooth_len, step_px);
                fprintf(stderr, "ai intent smooth max: car=%d max=%.2f avg30=%.2f\n", c->id,
                        sm_max, sm_avg30);
            }
        }
    }
    if (getenv("MOON_AI_LAB_TRACE") && sec != last_sec) {
        last_sec = sec;
        fprintf(stderr,
                "ai intent: trails=%d decisions=[cruise=%d follow=%d overtake=%d defend=%d "
                "abort=%d let=%d] frame=%u\n",
                trails, count[0], count[1], count[2], count[3], count[4], count[5], sec * 60u);
    }
}

/* Stage 1 evidence and the panel/log overlays. The lap limit was lifted in
   gt4_race_run_set_ai_lab_drive; this logs the configured count and the
   live lap count once a race second, proving the field passes it without a
   finish. It draws the menu and both logs. */
static void draw_ai_lab(race_game *g, double dt)
{
    if (!g || !g->ai_lab || !g->run)
        return;
    if (g->lab_calc_on || g->lab_act_on || g->ai_lab_view == AI_LAB_TOP_VIEW) {
        if (g_lab_aware_run != g->run) {
            g_lab_aware_run = g->run;
            for (int i = 0; i < MOON_MAX_CARS; i++)
                g->lab_ai_prev_decision[i] = g->lab_ai_prev_target[i] = -1;
        }
        gt4_race_run_ai_aware(g->run, &g_lab_aware, g->lab_aggression);
        g->lab_contact_now = g_lab_aware.contact;
        if (g->lab_contact_now)
            g->lab_contact_frames++;
        /* Field-wide actuation: every present car turns its chosen offset
           into its own steering, once per simulation frame. CRUISE/ABORT
           write nothing; VANILLA is still refused in the core. */
        if (g_lab_aware.n > 0) {
            unsigned f = gt4_race_run_frames(g->run);
            if (f != g->lab_apply_frame) {
                g->lab_apply_frame = f;
                for (int i = 0; i < g_lab_aware.n; i++) {
                    gt4_ai_car *c = &g_lab_aware.car[i];
                    if (!c->present)
                        continue;
                    c->applied_lateral = gt4_race_run_ai_apply_lateral(
                        g->run, i, c->lateral_cmd, c->clear_l, c->clear_r,
                        g->lab_aggression);
                }
            }
        }
        if (g->lab_act_on)
            lab_act_from_aware(g);
    }
    {
        unsigned f = gt4_race_run_frames(g->run), second = f / 60u;
        if (second != g->lab_log_second) {
            g->lab_log_second = second;
            if (getenv("MOON_AI_LAB_TRACE")) {
                uint32_t cond = gt4_race_run_conductor(g->run);
                {
                    int vis = 0;
                    char ids[512] = {0};
                    int shown = gt4_race_run_cars(g->run) +
                                gt4_race_run_phantom_count(g->run);
                    for (int i = 0; i < shown; i++) {
                        float pp[3], rr[9], sx, sy, dep;
                        int ok = i < gt4_race_run_cars(g->run)
                                     ? gt4_race_run_pose(g->run, i, pp, rr, NULL)
                                     : gt4_race_run_phantom_pose(
                                           g->run, i - gt4_race_run_cars(g->run), pp, rr, NULL);
                        if (!ok || !race_view_world_to_screen(g->view, pp, &sx, &sy, &dep) ||
                            sx < 0.f || sx >= 640.f || sy < 0.f || sy >= 448.f)
                            continue;
                        vis++;
                        if (strlen(ids) < sizeof ids - 8)
                            snprintf(ids + strlen(ids), sizeof ids - strlen(ids), "%s%d",
                                     ids[0] ? "," : "", i);
                    }
                    fprintf(stderr, "ai lab screen: visible=%d cars=[%s] frame=%u\n", vis, ids,
                            f);
                }
                int cars = gt4_race_run_cars(g->run);
                int order[MOON_MAX_CARS];
                int n = cars < MOON_MAX_CARS ? cars : MOON_MAX_CARS;
                char laps[160] = {0}, ord[160] = {0};
                for (int i = 0; i < n; i++) {
                    uint32_t c = gt4_race_run_car(g->run, i);
                    char one[32];
                    snprintf(one, sizeof one, "%s%d", i ? "," : "",
                             (int)(int16_t)GT4_U16(c + CAR_POSITION + CAR_BLOCK_LAP_COUNT));
                    strncat(laps, one, sizeof laps - strlen(laps) - 1);
                    order[i] = (int)GT4_U8(cond + CONDUCTOR_FIELD_POSITION_ORDER_U +
                                           (uint32_t)i * 4);
                    snprintf(one, sizeof one, "%s%d", i ? "," : "", order[i]);
                    strncat(ord, one, sizeof ord - strlen(ord) - 1);
                }
                {
                    uint32_t race = GT4_U32(cond);
                    fprintf(stderr,
                            "ai lab lap: t=%.1fs official_laps=[%s] course_laps=%u "
                            "session_laps=%u player_finished=%.1f run_finished=%d order=[%s] "
                            "hero=%d field=%d pairs=%d contact=%d contact_frames=%d "
                            "act[cruise=%d follow=%d overtake=%d defend=%d abort=%d let=%d] "
                            "c0[dec=%d lat=%.2f app=%.2f]\n",
                            (double)f / 60.0, laps, gt4_race_run_original_laps(g->run),
                            race ? GT4_U32(race) : 0, g->finished,
                            gt4_race_run_finished(g->run), ord, ai_hero_request,
                            g->ai_difficulty, g_lab_aware.pairs, g->lab_contact_now,
                            g->lab_contact_frames, g->lab_act_count[0],
                            g->lab_act_count[1], g->lab_act_count[2], g->lab_act_count[3],
                            g->lab_act_count[4], g->lab_act_count[5],
                            g_lab_aware.n > 0 ? g_lab_aware.car[0].decision : -1,
                            g_lab_aware.n > 0 ? g_lab_aware.car[0].lateral_cmd : 0.f,
                            g_lab_aware.n > 0 ? g_lab_aware.car[0].applied_lateral : 0.f);
                }
            }
        }
    }
    if (!g->hud)
        return;
    draw_intent_trails(g);
    draw_lab_panel(g);
    draw_lab_calc(g, dt);
    draw_lab_act(g, dt);
}


void race_game_draw_hud(race_game *g, double dt)
{
    gt4_race_hud r;
    race_hud_state s;
    if (!g || !g->ready || !g->run || !g->vol)
        return;
    /* Original: func_0033F2E8 +0x458..0x49C: scene correction precedes HUD.
       ResultLicense supplies its own correction/saturation through screen;
       do not correct its capture twice. */
    int32_t license_state;
    uint32_t license_time;
    int license_failure = !g->replaying && g->finished >= 0 &&
                          race_game_license_result(g, &license_state, &license_time) &&
                          license_state <= 0;
    if (!license_failure) {
        int options[4];
        race_pause_display_options_for(g->replaying, options);
        screen_setting_draw(&g->screen_setting, options);
    }
    if (g->cinema.on && g->cinema.clean) {
        if (g->pause)
            draw_pause(g, dt);
        return;
    }
    if (g->split) {
        split_hud(g, dt);
        return;
    }
    g->pad = plat_sdl_pad(0);
    if (getenv("MOON_RACE_SNAPSHOT"))
        return; /* tests: the captured scene alone */
    if (getenv("MOON_RACE_FILM"))
        return; /* P: clean filming frame */
    /* the replay: the display off as replay_display_enable's default
       (P: what it shows when on is not read) */
    if (!g->hud) {
        g->hud = race_hud_open(g->vol);
        race_hud_set_icon(g->hud, hud_icon, g);
    }
    if (!g->ai_lab) { /* the lab's HUD filter hides the music plate too */
        char title[96], artist[96];
        if (race_audio_music_title(g->audio, title, sizeof title, artist, sizeof artist)) {
            static char last[96];
            race_hud_music(g->hud, title, artist);
            if (getenv("MOON_SOUND_TRACE") && strcmp(last, title)) {
                fprintf(stderr, "race music title: %s / %s\n", title, artist);
                snprintf(last, sizeof last, "%s", title);
            }
        } else
            race_hud_music(g->hud, "", ""); /* no racing track yet in this race */
    }
    if (g->hud_course[0]) { /* the course's map and logo (the replay's opening shows the logo) */
        race_hud_set_course(g->hud, g->hud_course);
        g->hud_course[0] = 0;
    }
    /* 0039CDF0/0039EC40: a change of watched entry queues the replay name.
       Presentation alone reads the option word; the simulation is untouched. */
    if (g->hud && !g->ai_lab) {
        int watched = watched_car(g);
        race_hud_draw_car_name(g->hud, watched >= 0 && watched < 6 ? g->hud_names[watched] : "",
                               watched, g->replaying ? (g->rmode == 0 ? 4 : g->rmode == 1 ? 3 : 2) : 0,
                               menu_race_display_flags(NULL), g->car_cam, g->held ? 0 : (float)dt);
    }
    if (g->replaying && g->rmode != 2) { /* Normal and Dive: no display, the logo */
        race_hud_draw_replay(g->hud, NULL, 0, 1);
        race_hud_draw_music(g->hud, g->held ? 0.f : (float)dt);
        replay_opening(g);
        replay_overlay(g);
        plat_video_set_view(
            640, 448); /* the frame's 448 lines, as race_hud_draw leaves it: no black band below */
        return;
    }
    if (!g->hud) {
        g->hud = race_hud_open(g->vol);
        race_hud_set_icon(g->hud, hud_icon, g);
    }
    if (g->hud_course[0]) {
        race_hud_set_course(g->hud, g->hud_course);
        g->hud_course[0] = 0;
    }
    if (!gt4_race_run_hud(g->run, watched_car(g), &r))
        return;
    memset(&s, 0, sizeof s);
    s.display_hidden = ~menu_race_display_flags(NULL);
    s.rank = r.rank;
    s.cars = gt4_race_run_cars(g->run);
    s.map_cars = gt4_race_run_field_size(g->run);
    s.lap = r.lap;
    s.laps = r.laps;
    s.lap_time = r.lap_time;
    s.best_lap = r.best_lap;
    s.last_lap = r.last_lap;
    s.speed = r.speed;
    s.rpm = r.rpm;
    s.gear = r.gear;
    s.suggested_gear = r.suggested_gear;
    s.suggested_gear_flash = r.suggested_gear_flash;
    s.throttle = r.throttle;
    s.brake = r.brake;
    s.replay = g->replaying;
    s.side_g = r.side_g;
    { /* 0039E7CC..0039E818: presentation reads 00344680, angle multiplied by -90. */
        uint32_t car = gt4_race_run_car(g->run, watched_car(g));
        s.steering = GT4_F32(car + CAR_HUD_STEERING);
        s.steering_kind = GT4_U8(car + CAR_HUD_STEERING_KIND);
    }
    s.shift_lamp = r.shift_lamp;
    s.fuel = r.fuel;
    s.fuel_cap = r.fuel_cap;
        s.has_boost = r.has_boost;
    s.boost = r.boost;
    memcpy(s.tire_rgb, r.tire_rgb, sizeof s.tire_rgb);
    { /* 0039E790..0039E7C8: meter follows service state, not camera. */
        uint32_t car = gt4_race_run_car(g->run, watched_car(g));
        s.refueling = gt4_pit_refueling(GT4_U16(car + CAR_FIELD_UNK_5BC), GT4_U16(car + CAR_5BE));
    }
    s.rev_limit = r.rev_limit;
    {
        uint32_t car = gt4_race_run_car(g->run, watched_car(g));
        s.oil_sign = race_hud_oil_sign_settings(GT4_F32(car + CAR_ENGINE_WEAR + 8),
                                       GT4_F32(0x00620340u), GT4_U8(0x00620DA4u),
                                           GT4_U8(0x00620DB0u));
    }
    s.aid = r.aid;
    s.brake_lock = r.brake_lock;
    s.driving = r.driving;
    s.start_frames = r.start_frames;
    s.count_frames = r.count_frames;
    s.rolling = r.rolling;
    s.start_seconds = r.start_seconds;
    s.intro_elapsed = r.intro_elapsed;
    s.aspec_points = r.aspec_points;
    s.finished = r.finished;
    if (g->last_prepared && license_exam(g)) {
        /* RaceDisplayLicense 003BD150/003BD4F0: reference times and
           contact count belong to the examination conductor. */
        uint32_t cond = gt4_race_run_conductor(g->run);
        s.license = 1;
        for (int i = 0; i < 3; i++)
            s.license_times[i] = gt4_career_license_time(g->last_event_row, i);
        s.license_pylon_limit = GT4_U8(cond + CONDUCTOR_FIELD_UNK_F85E);
        s.license_pylons = (int16_t)GT4_U16(cond + CONDUCTOR_FIELD_UNK_1003C);
        s.license_wait = gt4_license_wait(cond, 0);
        int shown = 0;
        for (int i = 0; i < s.cars && i < 6; i++) {
            float x, y;
            if (gt4_race_run_xy(g->run, i, &x, &y) == 3)
                shown++;
        }
        s.license_rank = shown >= 2;
    }
    s.speed_scale = (float)(r.speed_steps * (g->unit == 1 ? 50 : 80));
    s.tacho_scale = r.tacho_scale;
    s.odometer = r.odometer;
    for (int i = 0; i < s.map_cars && i < MOON_MAX_CARS; i++)
        s.map_show[i] = gt4_race_run_xy(g->run, i, &s.map_x[i], &s.map_y[i]);
    if (gt4_race_run_frames(g->run) % 60 == 0) {
        int dots = 0;
        for (int i = 0; i < s.map_cars && i < MOON_MAX_CARS; i++)
            if (s.map_show[i] == 3 || s.map_show[i] == 2)
                dots++;
        fprintf(stderr, "hud map: field=%d dots=%d\n", s.map_cars, dots);
    }
    s.unit = g->unit;
    s.signal = r.signal;
    { /* func_0035FC80 reads the car's +0x712 while it has not finished */
        uint32_t car = gt4_race_run_car(g->run, 0);
        s.penalty = car && !r.finished ? (int)GT4_U16(car + CAR_FIELD_UNK_712) : 0;
    }
    s.panel = g->camera != 1 || g->start_cam_on ||
              g->tv_on; /* the onboard panel with the views from the car (and the start's) */
    if (g->replaying)
        s.panel =
            g->car_cam; /* the replay: the simple panel under the TV cameras, the gauges on the car (rv_02, rv_05) */
    if (g->bspec_ui) { /* B-Spec's display (003A2360 cases 2/3, the panel's +0x18): no gauges, the race's time, the tyres */
        uint32_t cond = gt4_race_run_conductor(g->run),
                 car = gt4_race_run_car(g->run, watched_car(g));
        s.panel = 0;
        s.bspec = 1;
        if (watched_car(g) != 0)
            memset(s.tire_rgb, 0, sizeof s.tire_rgb);
        s.total_time = GT4_U32(cond + CONDUCTOR_FIELD_RACE_CLOCK_U) / 3; /* func_00358440 */

    }
    int license_failed = 0;
    if (s.license && r.finished) {
        int32_t state;
        uint32_t time;
        license_failed = race_game_license_result(g, &state, &time) && state <= 0;
    }
    if (license_failed) {
        /* 003E0E38 "screen" owns the race viewport during failure.
           Preserve this frame before the HUD; other result primitives
           then draw over a black canvas, as the slot 03 reference. */
        g->license_screen = video_grab(g->license_screen, 0, 0, 640, 448);
        const uint8_t black[4] = {0, 0, 0, 255};
        plat_video_set_view(640, 480);
        plat_draw_quad(NULL, 0, 0, 640, 480, 0, 0, 1, 1, black);
        plat_video_set_view(640, 448);
    } else if (g->bspec_ui && race_bspec_mode(g->bspec_ui) == 1) {
        /* B-Spec's Race Monitor over the whole screen (003DA150: the race
           not drawn under it, +0x38) */
        const uint8_t black[4] = {0, 0, 0, 255};
        plat_video_set_view(640, 480);
        plat_draw_quad(NULL, 0, 0, 640, 480, 0, 0, 1, 1, black);
        g->bspec_hud = &s;
        race_bspec_draw(g->bspec_ui);
        g->bspec_hud = NULL;
        race_hud_draw_tooltip(g->hud, race_bspec_tooltip(g->bspec_ui),
                              race_bspec_light(g->bspec_ui));
        plat_video_set_view(640, 448);
    } else {
        if (g->ai_lab)
            race_hud_draw_position(g->hud, &s); /* the lab keeps position only */
        else
            race_hud_draw(g->hud, &s, g->pause ? 0.f : (float)dt); /* held with the race */
        draw_ai_lab(g, dt);
        {
            gt4_elimination_hud eh;
            if (gt4_race_run_elimination_hud(g->run, &eh)) {
                static const uint8_t white[4] = {255, 255, 255, 255};
                static const uint8_t red[4] = {235, 45, 45, 255};
                static const uint8_t dark_red[4] = {105, 18, 18, 255};
                static const uint8_t dim[4] = {170, 170, 170, 210};
                unsigned phase = (gt4_race_run_frames(g->run) / 30) & 1;
                char line[160];
                uint8_t panel[4] = {0, 0, 0, 170};
                plat_draw_quad(NULL, 430, 64, 196, 86, 0, 0, 1, 1, panel);
                if (eh.warning) {
                    race_hud_text(g->hud, "hm_16#1*86,88", 528, 48, 4 | 3, red,
                                  "ELIMINATION ZONE");
                }
                snprintf(line, sizeof line, "REMAINING  %d/%d", eh.remaining, eh.field_size);
                race_hud_text(g->hud, "hm_16#1*86,88", 438, 68, 4, white, line);
                if (eh.player_last)
                    snprintf(line, sizeof line, "YOU ARE LAST");
                else
                    snprintf(line, sizeof line, "NEXT OUT  %s", eh.next_name);
                race_hud_text(g->hud, "hm_16#1*86,88", 438, 88, 4,
                              eh.warning && phase ? dark_red : red, line);
                for (int i = 0; i < eh.eliminated_count && i < 3; i++)
                    race_hud_text(g->hud, "hm_16#1*78,80", 438, 108 + i * 14, 4, dim,
                                  eh.last_names[i]);
                if (eh.warning && eh.player_last) {
                    float pulse = .09f * (1.f + sinf((float)gt4_race_run_frames(g->run) *
                                                     6.2831853f / 30.f));
                    uint8_t v[4] = {255, 0, 0, (uint8_t)(pulse * 255.f)};
                    plat_draw_quad(NULL, 0, 0, 640, 8, 0, 0, 1, 1, v);
                    plat_draw_quad(NULL, 0, 440, 640, 8, 0, 0, 1, 1, v);
                    plat_draw_quad(NULL, 0, 0, 8, 448, 0, 0, 1, 1, v);
                    plat_draw_quad(NULL, 632, 0, 8, 448, 0, 0, 1, 1, v);
                }
                if (gt4_race_run_elimination_thunder(g->run) && eh.card_kind &&
                    eh.card_age < 12) {
                    static const struct {
                        float x, y, w, h;
                    } bolt[] = {{318, 0, 5, 55}, {300, 50, 24, 5}, {304, 55, 5, 45},
                                {286, 95, 24, 5}, {292, 100, 5, 40}, {276, 135, 22, 5},
                                {282, 140, 5, 50}, {264, 185, 24, 5}, {270, 190, 5, 30}};
                    uint8_t flash[4] = {255, 255, 255, (uint8_t)((12 - eh.card_age) * 14)};
                    plat_draw_quad(NULL, 0, 0, 640, 240, 0, 0, 1, 1, flash);
                    for (unsigned b = 0; b < sizeof bolt / sizeof bolt[0]; b++)
                        plat_draw_quad(NULL, bolt[b].x, bolt[b].y, bolt[b].w, bolt[b].h, 0, 0, 1,
                                       1, white);
                }
                if (eh.card_kind && eh.card_age < 150) {
                    uint8_t card[4] = {0, 0, 0, 190};
                    uint8_t card_tint[4] = {white[0], white[1], white[2],
                                             (uint8_t)(255 - eh.card_age < 0 ? 0 : 255 - eh.card_age)};
                    plat_draw_quad(NULL, 150, 128, 340, 116, 0, 0, 1, 1, card);
                    if (eh.card_kind == 3) {
                        snprintf(line, sizeof line, "ELIMINATED - P%d", eh.card_place);
                        race_hud_text(g->hud, "hb_24#0*125,125", 320, 156, 4 | 3, card_tint,
                                      line);
                    } else if (eh.card_kind == 2) {
                        snprintf(line, sizeof line, "WINNER - %s", eh.card_name);
                        race_hud_text(g->hud, "hb_24#0*125,125", 320, 156, 4 | 3, card_tint,
                                      line);
                    } else {
                        race_hud_text(g->hud, "hb_24#0*125,125", 320, 156, 4 | 3, card_tint,
                                      eh.card_name);
                        race_hud_text(g->hud, "hm_16#1*86,88", 320, 196, 4 | 3, card_tint,
                                      "HAS BEEN ELIMINATED");
                    }
                    if (eh.card_kind != 3) {
                        snprintf(line, sizeof line, "%d REMAINING", eh.card_remaining);
                        race_hud_text(g->hud, "hm_16#1*78,80", 320, 218, 4 | 3, dim, line);
                    }
                }
            }
        }
        if (g->bspec_ui) {
            g->bspec_hud = &s;
            race_bspec_draw(g->bspec_ui);
            g->bspec_hud = NULL;
            race_hud_draw_tooltip(g->hud, race_bspec_tooltip(g->bspec_ui),
                                  race_bspec_light(g->bspec_ui));
            plat_video_set_view(640, 448);
        }
    }
    /* the results, from the player's finish (ResultArcade's movie). The
       lab's race never finishes, so it never opens a results board. */
    if (!g->ai_lab && r.finished && !g->replaying &&
        g->mission_presentation < GT4_MISSION_RETURN)
        draw_result(g, s.cars, dt);
    if (g->replaying) {
        replay_opening(g);
        replay_overlay(g);
        plat_video_set_view(640, 448);
    } else {
        race_pitmenu_draw(g->pitmenu); /* 003DD690, under the pause */
        draw_pause(g, dt);
    }
}
