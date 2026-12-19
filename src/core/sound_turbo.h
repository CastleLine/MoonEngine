/* The turbo layer: intake breathing on top of GT4's recorded engine banks.
 *
 * sounds/SOUND-TURBO-STUDY.md is the spec. Two phases off one air path:
 *   VRIUUUUUU (throttle held) - intake suction noise through the car's formant,
 *                               whistle riding on top, rising with spool.
 *   SUTUTUTUTU (lift)         - compressor surge: the same formant chopped into
 *                               8-15 ms chuffs at 12-34 Hz, decaying 0.3-0.6 s.
 *   PUSHH (lift, BOV kits)    - vented burst, bandpass sweeping 6k -> 2k, ~110 ms.
 *
 * Stage sets the character: 1 small (fast spool, high vowel, flutter only),
 * 2 mid (small valve: short flutter + modest PUSHH), 3 big (slow spool, deep
 * vowel, big PUSHH). kit_hash jitters the vowel/whistle so every turbo differs.
 */
#ifndef GT4_SOUND_TURBO_H
#define GT4_SOUND_TURBO_H

typedef struct gt4_turbo_synth {
    int stage;            /* 1..3 */
    int valve;            /* 0 none (surge), 1 small BOV, 2 big BOV */
    float spool;          /* seconds to build boost */
    float bmax;           /* peak boost, 0..1.25 */
    float formant;        /* Hz, intake vowel */
    float whistle_hz;     /* blade-pass centre */
    float sr;
    float boost;
    float th_prev;
    float s_low, s_band, s_q;   /* suction SVF */
    float c_low, c_band;        /* chuff SVF (surge) */
    float chp_x, chp_y;         /* chuff high-pass (kills the drum body) */
    float c_f;                  /* chuff centre Hz */
    float g_low, g_band, g_q;   /* event SVF (surge / BOV) */
    float w_phase;
    unsigned rng;
    float surge_left, surge_rate, chuff_phase, chuff_env, surge_amp;
    float surge_bf; /* boost at trigger: held so the train does not fade on its own */
    float surge_att;
    float chirp_phase, chirp_f, chuff_burst;
    float s_rate0, s_rate1, s_pitch0, s_pitch1, s_tone, s_noise, s_tau, s_burst;
    int flavor; float c_q;
    float bov_left, bov_len, bov_env;

    /* state-driven dynamic flutter: trapped pressure + gliding chuff VCA */
    unsigned dyn_rng;
    float dyn_pressure;      /* trapped boost energy, 0..~1 */
    float dyn_startp;        /* pressure at surge onset (rate/glide/amp origin) */
    int dyn_was_surging;
    float dyn_age;           /* seconds since surge onset (formant glide) */
    float dyn_progress;      /* 0..1 nominal glide progress */
    float dyn_gate;          /* smoothed surge on/off (chuff VCA gate) */
    float dyn_phase;         /* 0..1 chuff cycle */
    float dyn_jitter;        /* per-cycle rate jitter */
    float dyn_on_frac;       /* per-cycle burst fraction 0.5..0.6 */
    float dyn_cycle_amp;     /* per-cycle amplitude target ~0.8..1.2 */
    float dyn_amp;           /* smoothed per-cycle amplitude */
    float dyn_rough, dyn_rough_target, dyn_rough_timer;
    float dyn_throttle_prev;
    float dyn_form_l, dyn_form_b;   /* gliding vowel band-pass */
    float dyn_upper_l, dyn_upper_b; /* upper vowel/body band */
    float dyn_air_l, dyn_air_b;     /* 2.4-6 kHz air */
    float dyn_air2_l, dyn_air2_b;   /* 6-12 kHz air */
} gt4_turbo_synth;

void gt4_turbo_init(gt4_turbo_synth *t, int stage, unsigned kit_hash, float sample_rate);
void gt4_turbo_set_seed(gt4_turbo_synth *t, unsigned seed);
/* TURBINEKIT row byte 8 is the stage/level (0 stock/factory, 1.. upgrades);
   byte 9 nonzero means a turbine is fitted. Layers are the sonic voices:
   1 = the measured R2 dynamic flutter (stock + upgrades 1-2);
   2 = placeholder larger/bright voice for upgrade 3+ (TODO: captain picks it). */
enum { GT4_TURBO_LAYER_NONE = 0, GT4_TURBO_LAYER_FLUTTER = 1, GT4_TURBO_LAYER_BIG = 2 };
int gt4_turbo_layer_for_stage(int stage);
void gt4_turbo_init_layer(gt4_turbo_synth *t, int layer, unsigned kit_hash, float sample_rate);
/* Add n mono samples of turbo layer into out. throttle 0..1, rpm engine rpm. */
void gt4_turbo_mix(gt4_turbo_synth *t, float throttle, int rpm, float *out, int n);
/* State-driven flutter: throttle 0..1, boost 0..1, rpm engine rpm. Surge is an
   emergent output of trapped boost versus throttle demand, not a lift event. */
void gt4_turbo_mix_state(gt4_turbo_synth *t, float throttle, float boost, int rpm,
                         float *out, int n);

#endif
