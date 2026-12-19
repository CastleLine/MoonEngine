/* The turbo layer — see sound_turbo.h and sounds/SOUND-TURBO-STUDY.md. */
#include "sound_turbo.h"
#include <math.h>
#include <string.h>
#include <stdlib.h>

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static float turbo_rand(gt4_turbo_synth *t) /* 0..1 */
{
    t->rng ^= t->rng << 13;
    t->rng ^= t->rng >> 17;
    t->rng ^= t->rng << 5;
    return (float)(t->rng & 0xffff) / 65535.f;
}

static float dyn_rand(gt4_turbo_synth *t) /* 0..1 */
{
    t->dyn_rng ^= t->dyn_rng << 13;
    t->dyn_rng ^= t->dyn_rng >> 17;
    t->dyn_rng ^= t->dyn_rng << 5;
    return (float)(t->dyn_rng & 0xffff) / 65535.f;
}

void gt4_turbo_init(gt4_turbo_synth *t, int stage, unsigned kit_hash, float sample_rate)
{
    memset(t, 0, sizeof *t);
    t->stage = stage < 1 ? 1 : stage > 3 ? 3 : stage;
    t->sr = sample_rate > 0.f ? sample_rate : 48000.f;
    /* stage table (SOUND-TURBO-STUDY.md §3b) */
    static const float spool[3] = {0.18f, 0.32f, 0.50f};
    static const float bmax[3] = {0.55f, 0.85f, 1.25f};
    static const float formant[3] = {1500.f, 1050.f, 720.f};
    static const float whistle[3] = {7800.f, 5600.f, 3300.f};
    static const int valve[3] = {0, 1, 2};
    t->spool = spool[t->stage - 1];
    t->bmax = bmax[t->stage - 1];
    t->valve = valve[t->stage - 1];
    /* per-kit jitter: +-8 % vowel, +-10 % whistle (every turbo has its own voice) */
    float j = (float)(kit_hash % 1000u) / 1000.f;      /* 0..1 */
    float k = (float)((kit_hash / 1000u) % 1000u) / 1000.f;
    t->formant = formant[t->stage - 1] * (0.92f + 0.16f * j);
    t->whistle_hz = whistle[t->stage - 1] * (0.90f + 0.20f * k);
    t->rng = kit_hash ? kit_hash : 0x1234567u;
    /* flutter flavors (MOON_TURBO_FLAVOR=1..5) - rate0->rate1 Hz, pitch0->pitch1 Hz,
       tone/noise mix, train tau, burst decay */
    static const float FL[11][8] = {
        { 9.f, 13.f, 1500.f, 900.f, 1.00f, 0.35f, 0.45f, 0.012f}, /* 1 WattGrowl: rising rate, falling note */
        {24.f, 11.f, 1500.f, 900.f, 1.00f, 0.50f, 0.45f, 0.012f}, /* 2 SpartanEngine: up to 34 then slew to 11 */
        {12.f, 16.f, 1400.f, 800.f, 1.00f, 0.00f, 0.45f, 0.010f}, /* 3 pure tone chops */
        {16.f, 22.f, 1800.f,1100.f, 0.80f, 0.70f, 0.40f, 0.010f}, /* 4 tone + more air */
        {20.f, 30.f, 2200.f,1400.f, 1.00f, 0.30f, 0.40f, 0.008f}, /* 5 high and fast */
        {12.f, 16.f, 1800.f,1600.f, 0.00f, 1.00f, 0.40f, 0.020f}, /* 6 pure noise chops, silence between */
        {18.f, 24.f, 2600.f,2200.f, 0.00f, 1.00f, 0.35f, 0.012f}, /* 7 brighter, faster noise chops */
        {11.f, 13.f, 4200.f,4000.f, 0.00f, 1.00f, 0.45f, 0.040f}, /* 8 SIBILANT: long airy "su" hiss, hard cut, gap */
        {14.f, 16.f, 6000.f,5600.f, 0.00f, 1.00f, 0.40f, 0.030f}, /* 9 brighter/faster "su" */
        {16.f, 16.f, 2800.f,2000.f, 0.65f, 1.00f, 0.80f, 0.020f}, /* 10 guide: Q5 bandpass 2.8k, 16 Hz, -30% gain/pulse, tone drops */
        {16.f, 16.f, 3200.f,2200.f, 0.35f, 1.00f, 0.80f, 0.020f}, /* 11 guide, less tone */
    };
    int fl = 1;
    const char *e = getenv("MOON_TURBO_FLAVOR");
    if (e) fl = atoi(e);
    if (fl < 1) fl = 1;
    if (fl > 11)
        fl = 11;
    t->flavor = fl;
    t->c_q = 0.77f;
    if (fl >= 8) {
        t->c_f = FL[fl - 1][2];
        t->c_q = 1.35f;
    }
    if (fl >= 10) {
        t->c_f = 2500.f;
        t->c_q = 0.20f;
    }
    if (fl == 11)
        t->c_f = 3200.f;
    t->s_rate0 = FL[fl-1][0]; t->s_rate1 = FL[fl-1][1];
    t->s_pitch0 = FL[fl-1][2]; t->s_pitch1 = FL[fl-1][3];
    t->s_tone = FL[fl-1][4]; t->s_noise = FL[fl-1][5];
    t->s_tau = FL[fl-1][6]; t->s_burst = FL[fl-1][7];
    t->s_q = 0.45f;
    t->g_q = 0.55f;
    /* the "tsu" of a chuff is a bright airy chirp, not a click: 2.8x the vowel
       (4 kHz on stage 1) so the train reads "sututut", not "tukutuku" */
    t->c_f = 3800.f;
    t->g_q = 1.05f;
    t->dyn_rng = (kit_hash ? kit_hash : 0x1234567u) * 2654435761u + 0x9e3779b9u;
    if (!t->dyn_rng)
        t->dyn_rng = 0x9e3779b9u;
    t->dyn_group_phase = 0.37f;
    t->dyn_pulse_drift = 1.f;
}

void gt4_turbo_set_seed(gt4_turbo_synth *t, unsigned seed)
{
    if (!t)
        return;
    if (!seed)
        seed = 1u;
    t->rng = seed;
    t->dyn_rng = seed * 2654435761u + 0x9e3779b9u;
    if (!t->dyn_rng)
        t->dyn_rng = 0x9e3779b9u;
    t->dyn_group_phase = dyn_rand(t);
}

void gt4_turbo_mix(gt4_turbo_synth *t, float throttle, int rpm, float *out, int n)
{
    const float dt = 1.f / t->sr;
    throttle = clampf(throttle, 0.f, 1.f);
    float flow = clampf((float)rpm / 2500.f, 0.f, 1.f);
    float target = t->bmax * throttle * flow;
    /* spool / decay (this call is a whole block, so step over n samples) */
    const float dtb = (float)n / t->sr;
    if (throttle > 0.05f)
        t->boost += (target - t->boost) * clampf(dtb / (t->spool * 0.5f), 0.f, 1.f);
    else
        t->boost -= t->boost * clampf(dtb / 0.18f, 0.f, 1.f);
    if (t->boost < 0.f)
        t->boost = 0.f;

    /* lift edge: surge (no valve) or PUSHH (valve fitted) */
    if (t->th_prev > 0.30f && throttle < 0.05f && t->boost > 0.30f) {
        if (t->valve == 0) {
            t->surge_left = 1.2f;
            t->surge_rate = t->s_rate0;
            t->chirp_f = t->s_pitch0;
            t->chuff_burst = 1.f;
            t->surge_amp = 0.45f;
            t->surge_att = 0.f;
            t->surge_bf = t->boost / t->bmax;
            t->chuff_phase = 0.f;
            t->chuff_env = 1.f;
        } else if (t->valve == 1) {
            t->surge_left = 1.0f;
            t->surge_rate = 18.f + 8.f * (t->boost / t->bmax);
            t->surge_amp = 0.45f;
            t->surge_bf = t->boost / t->bmax;
            t->chuff_phase = 0.f;
            t->chuff_env = 0.9f;
            t->bov_left = t->bov_len = 0.16f;
            t->bov_env = 0.55f;
        } else {
            t->bov_left = t->bov_len = 0.30f;
            t->bov_env = 1.0f;
        }
    }
    t->th_prev = throttle;

    float sf = 2.f * sinf(3.14159265f * clampf(t->formant, 80.f, t->sr * 0.2f) / t->sr);
    float cf = 2.f * sinf(3.14159265f * clampf(t->c_f, 80.f, t->sr * 0.2f) / t->sr);
    float gf = 2.f * sinf(3.14159265f * clampf(t->formant * 1.15f, 80.f, t->sr * 0.2f) / t->sr);
    float bf = clampf(t->boost / t->bmax, 0.f, 1.f);

    for (int i = 0; i < n; i++) {
        float noise = turbo_rand(t) * 2.f - 1.f;
        /* suction SVF (bandpass) */
        float low = t->s_low + sf * t->s_band;
        float high = noise - low - t->s_q * t->s_band;
        t->s_low = low;
        t->s_band += sf * high;
        /* chuff SVF (surge) */
        float clow = t->c_low + cf * t->c_band;
        float chigh = noise - clow - t->c_q * t->c_band;
        t->c_low = clow;
        t->c_band += cf * chigh;
        /* event SVF — BOV sweep: 6 kHz down to 1.8 kHz across the burst */
        float gf2 = gf;
        if (t->bov_left > 0.f) {
            float bu = 1.f - clampf(t->bov_left / t->bov_len, 0.f, 1.f);
            float bf_hz = 6000.f + (1800.f - 6000.f) * bu;
            gf2 = 2.f * sinf(3.14159265f * clampf(bf_hz, 80.f, t->sr * 0.2f) / t->sr);
        }
        float glow = t->g_low + gf2 * t->g_band;
        float ghigh = noise - glow - t->g_q * t->g_band;
        t->g_low = glow;
        t->g_band += gf2 * ghigh;

        float v = 0.f;
        /* VRIUUUUUU: suction body + whistle */
        v += t->s_band * (throttle * (0.20f + 0.55f * bf)) * 0.55f;
        t->w_phase += 6.2831853f * t->whistle_hz * (0.55f + 0.45f * bf) * dt;
        if (t->w_phase > 6.2831853f)
            t->w_phase -= 6.2831853f;
        v += sinf(t->w_phase) * (0.06f * bf) * (0.3f + 0.7f * throttle);

        /* SUTUTUTUTU: a train of short PITCHED notes (the wheel's own tone, falling),
           noise on top, rate slewing as the pipe empties - see
           sounds/ENGINE-SOUND-RESEARCH.md (SpartanEngine, WattGrowl). */
        if (t->surge_left > 0.f) {
            t->surge_left -= dt;
            if (t->surge_att < 1.f)
                t->surge_att += dt / 0.006f;
            t->chuff_phase += t->surge_rate * dt;
            if (t->chuff_phase >= 1.f) {
                t->chuff_phase -= 1.f;
                if (t->flavor >= 10) { /* guide: each pulse -30 % and the rate slows 4 % */
                    t->chuff_burst *= 0.7f;
                    t->surge_rate *= 0.96f;
                } else {
                    t->chuff_burst = 0.7f + 0.3f * turbo_rand(t);
                }
            }
            t->surge_rate += (t->s_rate1 - t->surge_rate) * (dt / 0.25f);
            t->chirp_f += (t->s_pitch1 - t->chirp_f) * (dt / 0.25f);
            t->chirp_phase += 6.2831853f * t->chirp_f * dt;
            if (t->chirp_phase > 6.2831853f)
                t->chirp_phase -= 6.2831853f;
            t->chuff_burst *= expf(-dt / t->s_burst);
            t->chuff_env *= expf(-dt / t->s_tau);
            if (t->flavor == 8 || t->flavor == 9) {
                /* the "su": hiss ramps in over 15 ms, holds, then stops dead; gap after */
                float ph = t->chuff_phase, g;
                if (ph < 0.15f) g = ph / 0.15f;
                else if (ph < 0.50f) g = 1.f;
                else if (ph < 0.55f) g = (0.55f - ph) / 0.05f;
                else g = 0.f;
                v += t->c_band * g * t->chuff_env * t->surge_att * 0.10f;
            } else {
                float note = sinf(t->chirp_phase) * t->s_tone + t->c_band * t->s_noise;
                float gs = t->flavor >= 10 ? 0.45f : 1.0f;
                v += note * gs * t->chuff_burst * t->chuff_env * t->surge_att * t->surge_amp * 1.2f;
            }
        }
        /* PUSHH */
        if (t->bov_left > 0.f) {
            t->bov_left -= dt;
            float u = 1.f - clampf(t->bov_left / t->bov_len, 0.f, 1.f);
            float env = expf(-u * 3.0f) * (u < 0.04f ? u / 0.04f : 1.f);
            v += t->g_band * env * t->bov_env * 2.4f;
        }
        out[i] += v;
    }
}

/* State-driven flutter.  Surge is not triggered by a lift edge: a pressure
   reservoir charges from spooled boost while the throttle can feed it, and
   drains only through pulses when the throttle is below what that pressure
   needs.  A full lift has no compressor feed so the train lasts as long as the
   trapped boost; part throttle keeps feeding it and keeps fluttering.  Pulses
   come in jittered bunches: ~30 Hz grain inside ~11-14 Hz bunches, with the
   bunch rate climbing as the reservoir empties. */
void gt4_turbo_mix_state(gt4_turbo_synth *t, float throttle, float boost, int rpm,
                         float *out, int n)
{
    const float dt = 1.f / t->sr;
    throttle = clampf(throttle, 0.f, 1.f);
    boost = clampf(boost, 0.f, 1.5f);
    const int si = t->stage - 1;
    /* per stage: trapped-pressure cost per grain, reservoir floor, bunch rate
       0..1 sweep, sweep span seconds, grain length, two-vowel formant bank */
    static const float cost[3] = {0.015f, 0.0125f, 0.0105f};
    static const float floorp[3] = {0.034f, 0.031f, 0.027f};
    static const float grp0[3] = {11.5f, 11.3f, 10.8f};
    static const float grp1[3] = {14.0f, 13.9f, 13.6f};
    static const float span[3] = {1.55f, 1.85f, 2.25f};
    static const float plen[3] = {0.0080f, 0.0090f, 0.0105f};
    static const float freq_low[3] = {270.f, 280.f, 240.f};
    static const float freq_mid[3] = {1180.f, 1320.f, 1500.f};
    static const float freq_hi[3] = {3200.f, 3600.f, 4400.f};
    /* stage 1/2: low JDM vowel; stage 3: bright LilFlutter vowel */
    static const float w_low[3] = {1.00f, 1.00f, 0.50f};
    static const float w_mid[3] = {0.195f, 0.210f, 0.30f};
    static const float w_hi[3] = {0.105f, 0.115f, 0.215f};
    const float q_low = 0.15f, q_mid = 0.15f, q_hi = 0.10f;
    const float target = boost * boost;
    float rf = 0.78f + 0.42f * clampf((float)rpm / 7000.f, 0.f, 1.2f);
    float fs = rf * (t->dyn_pulse_drift > 0.5f ? t->dyn_pulse_drift : 1.f);
    float f_low = 2.f * sinf(3.14159265f * clampf(freq_low[si] * fs, 60.f, t->sr * 0.2f) / t->sr);
    float f_mid = 2.f * sinf(3.14159265f * clampf(freq_mid[si] * fs, 60.f, t->sr * 0.2f) / t->sr);
    float f_hi = 2.f * sinf(3.14159265f * clampf(freq_hi[si] * fs, 60.f, t->sr * 0.2f) / t->sr);
    float sf = 2.f * sinf(3.14159265f * clampf(t->formant, 80.f, t->sr * 0.2f) / t->sr);
    float gf = 2.f * sinf(3.14159265f * clampf(t->formant * 1.15f, 80.f, t->sr * 0.2f) / t->sr);
    float bf = clampf(boost, 0.f, 1.2f);

    /* PUSHH stays for valved stages: a real lift from boost vents the pipe. */
    if (t->valve > 0 && t->dyn_throttle_prev > 0.30f && throttle < 0.05f && boost > 0.30f) {
        if (t->valve == 1) {
            t->bov_left = t->bov_len = 0.16f;
            t->bov_env = 0.55f;
        } else {
            t->bov_left = t->bov_len = 0.30f;
            t->bov_env = 1.0f;
        }
    }
    t->dyn_throttle_prev = throttle;

    for (int i = 0; i < n; i++) {
        float noise = dyn_rand(t) * 2.f - 1.f;
        /* state: trapped boost vs throttle demand, compressor feed at part throttle */
        int surging = t->dyn_pressure > floorp[si] && throttle < 0.88f * t->dyn_pressure;
        if (throttle > 0.02f) {
            float tau = surging ? 0.15f : 0.08f;
            float k = clampf(dt / tau, 0.f, 1.f) * throttle;
            t->dyn_pressure += (target - t->dyn_pressure) * k;
            if (t->dyn_pressure < 0.f)
                t->dyn_pressure = 0.f;
            if (t->dyn_pressure > 1.5f)
                t->dyn_pressure = 1.5f;
        }
        float group_hz = grp0[si] + (grp1[si] - grp0[si]) * t->dyn_progress;
        t->dyn_group_phase += group_hz * dt;
        if (t->dyn_group_phase >= 1.f) {
            t->dyn_group_phase -= 1.f;
            if (surging && t->dyn_bunch_left <= 0.f) {
                float rk = dyn_rand(t);
                int k = rk < 0.30f ? 2 : rk < 0.84f ? 3 : 4;
                t->dyn_bunch_left = (float)k;
                t->dyn_grain_timer = 0.f;
            }
        }
        if (surging) {
            t->dyn_progress += dt / span[si];
            if (t->dyn_progress > 1.f)
                t->dyn_progress = 1.f;
            if (t->dyn_bunch_left > 0.f) {
                t->dyn_grain_timer -= dt;
                if (t->dyn_grain_timer <= 0.f) {
                    float r1 = dyn_rand(t), r2 = dyn_rand(t), r3 = dyn_rand(t);
                    float len = plen[si] * (0.85f + 0.30f * r1);
                    if (r2 < 0.12f)
                        len *= 0.55f; /* occasional short tu */
                    t->dyn_pulse_age = 0.f;
                    t->dyn_pulse_len = len;
                    t->dyn_pulse_amp = 0.55f + 0.45f * r3;
                    t->dyn_pulse_drift = 0.96f + 0.08f * dyn_rand(t);
                    t->dyn_bunch_left -= 1.f;
                    if (t->dyn_bunch_left > 0.f) {
                        float r = dyn_rand(t);
                        float intra = (si == 2 ? 0.028f : 0.026f) * (0.69f + 0.46f * r);
                        if (intra < len * 1.1f)
                            intra = len * 1.1f;
                        t->dyn_grain_timer = intra;
                    } else {
                        t->dyn_grain_timer = 0.f;
                    }
                    t->dyn_pressure -= cost[si];
                    if (t->dyn_pressure < 0.f)
                        t->dyn_pressure = 0.f;
                }
            }
        } else {
            t->dyn_progress = 0.f;
            t->dyn_bunch_left = 0.f;
        }

        /* pulse envelope: fast attack, narrow, genuinely stops between pulses */
        float pulse = 0.f;
        if (t->dyn_pulse_age < t->dyn_pulse_len) {
            float u = t->dyn_pulse_age / t->dyn_pulse_len;
            float e = u < 0.18f ? sinf(1.5707963f * (u / 0.18f))
                                : cosf(1.5707963f * ((u - 0.18f) / 0.82f));
            pulse = e * e * t->dyn_pulse_amp;
        }
        t->dyn_pulse_age += dt;

        /* three vowel bands (low body / mid vowel / air) behind the pulse gate */
        float lo = t->dyn_low_l + f_low * t->dyn_low_b;
        float lh = noise - lo - q_low * t->dyn_low_b;
        t->dyn_low_l = lo;
        t->dyn_low_b += f_low * lh;
        float mo = t->dyn_mid_l + f_mid * t->dyn_mid_b;
        float mh = noise - mo - q_mid * t->dyn_mid_b;
        t->dyn_mid_l = mo;
        t->dyn_mid_b += f_mid * mh;
        float ho = t->dyn_hi_l + f_hi * t->dyn_hi_b;
        float hh = noise - ho - q_hi * t->dyn_hi_b;
        t->dyn_hi_l = ho;
        t->dyn_hi_b += f_hi * hh;
        float chuff = t->dyn_low_b * w_low[si] + t->dyn_mid_b * w_mid[si] + t->dyn_hi_b * w_hi[si];

        /* approved VRIUUUU suction layer */
        float slow = t->s_low + sf * t->s_band;
        float shigh = noise - slow - t->s_q * t->s_band;
        t->s_low = slow;
        t->s_band += sf * shigh;
        float v = t->s_band * (throttle * (0.20f + 0.55f * bf)) * 0.55f;
        t->w_phase += 6.2831853f * t->whistle_hz * (0.55f + 0.45f * bf) * dt;
        if (t->w_phase > 6.2831853f)
            t->w_phase -= 6.2831853f;
        v += sinf(t->w_phase) * (0.06f * bf) * (0.3f + 0.7f * throttle);

        /* PUSHH */
        float gf2 = gf;
        if (t->bov_left > 0.f) {
            float bu = 1.f - clampf(t->bov_left / t->bov_len, 0.f, 1.f);
            float bf_hz = 6000.f + (1800.f - 6000.f) * bu;
            gf2 = 2.f * sinf(3.14159265f * clampf(bf_hz, 80.f, t->sr * 0.2f) / t->sr);
        }
        float glow = t->g_low + gf2 * t->g_band;
        float ghigh = noise - glow - t->g_q * t->g_band;
        t->g_low = glow;
        t->g_band += gf2 * ghigh;
        if (t->bov_left > 0.f) {
            t->bov_left -= dt;
            float u = 1.f - clampf(t->bov_left / t->bov_len, 0.f, 1.f);
            float env = expf(-u * 3.0f) * (u < 0.04f ? u / 0.04f : 1.f);
            v += t->g_band * env * t->bov_env * 2.4f;
        }
        v += chuff * pulse * 1.35f;
        out[i] += v;
    }
}
