/* The actual app, fixed physics/input, at 60/30/15 drawing updates per
   second. Every 60 Hz sound tick must see the same camera and produce
   the same engine registers and PCM, including constant-RPM layers.
   This is a PC transport regression, not an original-waveform oracle. */
#include <SDL.h>
#include "plat_sdl.h"
#include "platform/platform.h"
static int fixture_music(plat_audio_cb cb, void *user)
{
    (void)cb;
    (void)user;
    return 0;
}
static void fixture_release(void *user)
{
    (void)user;
}
#define plat_audio_set_music fixture_music
#define plat_audio_release_music fixture_release
#define gt4_race_run_conductor fixture_conductor
#define gt4_race_run_finished fixture_finished
#define gt4_race_run_license_result fixture_license_result
#define gt4_race_run_hud fixture_hud
#define gt4_race_queue_take fixture_queue_take
#include "../../src/app/race_audio.c"
#undef plat_audio_set_music
#undef plat_audio_release_music
#undef gt4_race_run_conductor
#undef gt4_race_run_finished
#undef gt4_race_run_license_result
#undef gt4_race_run_hud
#undef gt4_race_queue_take
static Uint8 fixture_key[SDL_NUM_SCANCODES];
static const Uint8 *fixture_keys(int *n)
{
    if (n)
        *n = SDL_NUM_SCANCODES;
    return fixture_key;
}
static void observed_audio_step(race_audio *a, const gt4_race_run *run);
#define SDL_GetKeyboardState fixture_keys
#define race_audio_step observed_audio_step
#include "../../src/app/race_game.c"
#undef race_audio_step
#undef SDL_GetKeyboardState
/* Headless stand-ins for the race accessors and HUD font so the pause-wind
   regression can drive race_audio_update() without loading the disc. */
static float fixture_speed = 50.f;
extern uint8_t *gt4_phys_mem;
uint32_t fixture_conductor(const gt4_race_run *r)
{
    (void)r;
    return 0x100;
}
int fixture_finished(const gt4_race_run *r)
{
    (void)r;
    return 0;
}
int fixture_license_result(const gt4_race_run *r, int32_t *state, uint32_t *time)
{
    (void)r;
    if (state)
        *state = 0;
    if (time)
        *time = 0;
    return 0;
}
int fixture_hud(const gt4_race_run *r, int i, gt4_race_hud *out)
{
    (void)r;
    (void)i;
    memset(out, 0, sizeof *out);
    out->speed = fixture_speed;
    return 1;
}
int fixture_queue_take(uint32_t q, int32_t kind, uint32_t *value, int take)
{
    (void)q;
    (void)kind;
    (void)value;
    (void)take;
    return 0;
}
void app_music_download_open(void)
{
}
void hud_font_draw(int size, int x, int y, const char *text, int tracking,
                   const uint8_t rgba[4])
{
    (void)size;
    (void)x;
    (void)y;
    (void)text;
    (void)tracking;
    (void)rgba;
}
int hud_font_width(int size, const char *text, int tracking)
{
    (void)size;
    (void)text;
    (void)tracking;
    return 0;
}
int hud_font_height(int size)
{
    (void)size;
    return 8;
}
int hud_font_atlas_bytes(int size)
{
    (void)size;
    return 0;
}
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x)) {                                                                                \
            fprintf(stderr, "audio clock line %d: %s\n", __LINE__, #x);                            \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
enum { TICKS = 1200 };
typedef struct {
    float eye[3];
    gt4_engine_control engine[3];
    uint16_t pitch[VOICES];
    int16_t pcm[800 * 2];
} clock_frame;
static clock_frame reference[TICKS];
static int frame, batch, negative;
static int capture_stems;
static int listener_negative, chase_frames, manual_mode;
static int camera_cuts, cut_negative, checked_cuts;
static float previous_eye[3];
static void observed_audio_step(race_audio *a, const gt4_race_run *run)
{
    CHECK(a && frame<TICKS);
    if (capture_stems && batch > 1)
        CHECK(a->bgm_option==-1 && a->music_volume==0);
    /* Only the sound observation is held at 3500 RPM. Restore the sensor
       immediately: physics and input are identical across the runs. */
    unsigned car = gt4_race_run_car(run, 0);
    uint16_t rpm = GT4_U16(car + 0x104 + 0x4fa);
    GT4_U16(car + 0x104 + 0x4fa) = 3500;
    if (negative && batch > 1 && frame % batch)
        memcpy(a->camera_eye, previous_eye, sizeof previous_eye);
    if (camera_cuts && frame == 500) {
        float cut_eye[3];
        memcpy(cut_eye, a->camera_eye, sizeof cut_eye);
        cut_eye[0] += 1000;
        race_audio_camera_cut(a);
        gt4_car_listener l;
        listener(a, &l, cut_eye, a->camera_rows, a->camera_view);
        if (cut_negative)
            l.continuous = 1; /* Deliberately interpret the cut as camera velocity. */
        unsigned cond = gt4_race_run_conductor(run);
        unsigned entry = GT4_U32(GT4_U32(GT4_U32(GT4_U32(cond) + 0x60) + 8));
        gt4_car_sound_state state = a->state[0];
        gt4_car_sound_frame f;
        gt4_car_sound_out out;
        gt4_car_sound_frame_build(&f, &state, &out, entry, &l, 1, 0, 0);
        CHECK(!l.continuous && out.restart);
        CHECK(*(float *)(f.b + 0x50) == 1);
        checked_cuts++;
    }
    if (a->camera_view == 1 && frame >= 1000) {
        gt4_car_listener l;
        listener(a, &l, a->camera_eye, a->camera_rows, a->camera_view);
        /* 00379448 f12=0 current +10; f12=1 preceding +7C.
           Catching up with our own car must not transpose its pitch. */
        if (listener_negative) {
            float swap[3];
            memcpy(swap, l.eye, sizeof swap);
            memcpy(l.eye, l.eye_previous, sizeof swap);
            memcpy(l.eye_previous, swap, sizeof swap);
        }
        CHECK(!memcmp(l.eye_previous,a->camera_eye,sizeof l.eye_previous));
        CHECK(!memcmp(l.eye,a->eye_previous,sizeof l.eye));
        unsigned cond = gt4_race_run_conductor(run),
                 entry = GT4_U32(GT4_U32(GT4_U32(GT4_U32(cond) + 0x60) + 8));
        CHECK(GT4_U32(entry+0x3448)==manual_mode);
        CHECK(GT4_U8(car+0x546)==manual_mode);
        gt4_car_sound_state st = a->state[0];
        gt4_car_sound_frame f;
        gt4_car_sound_out out;
        gt4_car_sound_frame_build(&f, &st, &out, entry, &l, 1, 0, 0);
        CHECK(fabsf(*(float*)(f.b+0x50)-1.f)<0.0001f);
        chase_frames++;
    }
    race_audio_step(a, run);
    GT4_U16(car + 0x104 + 0x4fa) = rpm;
    clock_frame actual = {0};
    memcpy(actual.eye, a->camera_eye, sizeof actual.eye);
    for (int k = 0; k < 3; k++)
        actual.engine[k] = a->engine[0][k].control;
    for (int i = 0; i < VOICES; i++)
        actual.pitch[i] = a->regs[i].pitch;
    render(actual.pcm, 800, a);
    if (batch == 1)
        reference[frame] = actual;
    else if (memcmp(&reference[frame], &actual, sizeof actual)) {
        fprintf(stderr, "audio clock differs at tick %d with %d steps per draw\n", frame, batch);
        for (size_t byte = 0; byte < sizeof actual; byte++)
            if (((unsigned char *)&reference[frame])[byte] != ((unsigned char *)&actual)[byte]) {
                fprintf(stderr, "first differing byte %zu: %u/%u\n", byte,
                        ((unsigned char *)&reference[frame])[byte], ((unsigned char *)&actual)[byte]);
                break;
            }
        exit(1);
    }
    memcpy(previous_eye, a->camera_eye, sizeof previous_eye);
    frame++;
}
int main(int argc, char **argv)
{
    CHECK(argc>=2);
    const char *wind_mode = argc == 2 ? argv[1] : argc == 3 ? argv[2] : NULL;
    if (wind_mode && !strcmp(wind_mode, "--wind-pause-update")) {
        race_audio a = {0};
        a.mutex = SDL_CreateMutex();
        CHECK(a.mutex);
        a.have_setup = 1;
        if (!gt4_phys_mem) {
            gt4_phys_mem = calloc(1, 0x2000);
            CHECK(gt4_phys_mem);
        }
        video_settings vs;
        video_settings_init(&vs, 0, NULL);
        vs.current.speed_wind = 1;
        race_audio_pause(&a, 1);
        CHECK(SDL_AtomicGet(&a.music_paused) == 1);
        CHECK(SDL_AtomicGet(&a.wind_on) == 0);
        SDL_AtomicSet(&a.wind_speed, 12345);
        float eye[3] = {0, 0, 0}, rows[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
        gt4_race_run *run = (gt4_race_run *)&a;
        race_audio_update(&a, run, eye, rows, 0, -1, 0);
        CHECK(SDL_AtomicGet(&a.wind_on) == 0);
        CHECK(SDL_AtomicGet(&a.wind_speed) == 12345);
        int16_t pcm[1024];
        render(pcm, 512, &a);
        int ringing = 0;
        for (int i = 0; i < 1024; i++)
            ringing |= pcm[i] != 0;
        CHECK(!ringing);
        race_audio_pause(&a, 0);
        CHECK(SDL_AtomicGet(&a.music_paused) == 0);
        race_audio_update(&a, run, eye, rows, 0, -1, 0);
        CHECK(SDL_AtomicGet(&a.wind_on) == 1);
        int expected = (int)(fixture_speed * 3.6f * 100.f);
        CHECK(SDL_AtomicGet(&a.wind_speed) == expected);
        SDL_DestroyMutex(a.mutex);
        puts("PASS race wind: update while paused keeps wind silent, resume re-arms at live speed.");
        return 0;
    }
    if (wind_mode && (!strcmp(wind_mode, "--wind-pause") ||
                      !strcmp(wind_mode, "--wind-pause-negative"))) {
        int negative = !strcmp(wind_mode, "--wind-pause-negative");
        race_audio a = {0};
        a.mutex = SDL_CreateMutex();
        CHECK(a.mutex);
        SDL_AtomicSet(&a.music_paused, 1); /* isolate the wind: music stays silent */
        SDL_AtomicSet(&a.wind_speed, 20000); /* 200 km/h, clear gain */
        SDL_AtomicSet(&a.wind_on, 1);
        int16_t pcm[1024];
        render(pcm, 512, &a);
        int moving = 0;
        for (int i = 0; i < 1024; i++)
            moving |= pcm[i] != 0;
        CHECK(moving);
        race_audio_pause(&a, negative ? 0 : 1);
        SDL_AtomicSet(&a.music_paused, 1);
        if (negative)
            SDL_AtomicSet(&a.wind_on, 1); /* the stale wind the fix must not leave */
        memset(pcm, 0, sizeof pcm);
        render(pcm, 512, &a);
        int ringing = 0;
        for (int i = 0; i < 1024; i++)
            ringing |= pcm[i] != 0;
        CHECK(!ringing);
        CHECK(SDL_AtomicGet(&a.wind_on) == 0);
        race_audio_pause(&a, 0);
        CHECK(SDL_AtomicGet(&a.wind_on) == 0); /* no stale restore */
        SDL_AtomicSet(&a.music_paused, 1);
        memset(pcm, 0, sizeof pcm);
        render(pcm, 512, &a);
        int stale = 0;
        for (int i = 0; i < 1024; i++)
            stale |= pcm[i] != 0;
        CHECK(!stale);
        /* the next camera update is the one source of truth for the wind */
        SDL_AtomicSet(&a.wind_on, 1);
        render(pcm, 512, &a);
        int back = 0;
        for (int i = 0; i < 1024; i++)
            back |= pcm[i] != 0;
        CHECK(back);
        SDL_DestroyMutex(a.mutex);
        puts("PASS race wind: silent while paused, no stale restore, live again from speed.");
        return 0;
    }
    if(argc==3 && (!strcmp(argv[2],"--pause-music") || !strcmp(argv[2],"--pause-music-negative"))) {
        gt4_vol *vol=gt4_vol_open(argv[1],NULL);CHECK(vol);
        race_audio audio={0};
        audio.music=gt4_pcm_music_open(vol,"racing",8);
        gt4_pcm_music *reference=gt4_pcm_music_open(vol,"racing",8);
        CHECK(audio.music && reference);
        int16_t actual[1024],expected[1024];
        render_race_music(&audio,actual,512);gt4_pcm_music_render(expected,512,reference);
        CHECK(!memcmp(actual,expected,sizeof actual));
        race_audio_pause(&audio,1);
        if(!strcmp(argv[2],"--pause-music-negative")) SDL_AtomicSet(&audio.music_paused,0);
        for(int tick=0;tick<120;tick++) {
            memset(actual,1,sizeof actual);render_race_music(&audio,actual,512);
            for(int i=0;i<1024;i++) CHECK(actual[i]==0);
        }
        race_audio_pause(&audio,0);
        render_race_music(&audio,actual,512);gt4_pcm_music_render(expected,512,reference);
        CHECK(!memcmp(actual,expected,sizeof actual));
        gt4_pcm_music_close(audio.music);gt4_pcm_music_close(reference);gt4_vol_close(vol);
        puts("PASS race music: silence while paused, sample-exact continuation");return 0;
    }
    negative = argc == 3 && !strcmp(argv[2], "--negative");
    manual_mode =
        argc == 3 && (!strcmp(argv[2], "--manual") || !strcmp(argv[2], "--manual-negative"));
    listener_negative = argc == 3 && !strcmp(argv[2], "--listener-negative");
    cut_negative = argc == 3 && !strcmp(argv[2], "--cut-negative");
    camera_cuts = cut_negative || (argc == 3 && !strcmp(argv[2], "--camera-cuts"));
    int mute_negative = argc == 3 && !strcmp(argv[2], "--capture-stems-negative");
    int stems = capture_stems = argc == 3 && (!strcmp(argv[2], "--capture-stems") || mute_negative);
    plat_video_desc desc = {640, 448, 0, 0};
    CHECK(!plat_video_init(&desc));
    SDL_HideWindow(SDL_GetWindowFromID(1));
    const char *cars[] = {"crx_sir_90", "mustang_gt_05"};
    for (int c = 0; c < 2; c++)
        for (batch = 1; batch <= 4; batch *= 2) {
            race_game *g = race_game_open(argv[1]);
            char msg[256];
            CHECK(g);
            race_game_set_driving(
                g, 0, manual_mode && !(argc == 3 && !strcmp(argv[2], "--manual-negative")), 0, 0);
            CHECK(race_game_start(g,"tsukuba",cars[c],0,NULL,NULL,0,msg,sizeof msg));
            int ready = 0;
            for (int i = 0; i < 4000 && !ready; i++) {
                SDL_PumpEvents();
                SDL_Delay(5);
                ready = race_game_poll(g);
            }
            CHECK(ready==1);
            unsigned cond = gt4_race_run_conductor(g->run), race = GT4_U32(cond);
            GT4_U32(race + 0xbc) = 0;
            GT4_U32(cond + 0xcbfc) = 0;
            if (stems) {
#ifdef _WIN32
                _putenv_s("MOON_CAPTURE_NO_MUSIC", batch > 1 && !mute_negative ? "1" : "");
#else
                if (batch > 1 && !mute_negative)
                    setenv("MOON_CAPTURE_NO_MUSIC", "1", 1);
                else
                    unsetenv("MOON_CAPTURE_NO_MUSIC");
#endif
            }
            race_game_set_audio(g, stems && batch > 1 ? 120 : 0, stems && batch > 1, 120);
            race_game_update(g, 0);
            fixture_key[SDL_SCANCODE_UP] = 1;
            frame = 0;
            memset(previous_eye, 0, sizeof previous_eye);
            /* Avoid binary subtraction rounding the last 1/60 just below STEP. */
            for (int i = 0; i < TICKS / batch; i++)
                race_game_update(g, STEP * batch + 1e-12);
            CHECK(frame==TICKS);
            fixture_key[SDL_SCANCODE_UP] = 0;
            race_game_close(g);
            printf("PASS %s: %d ticks at %d steps/draw, camera, layers, pitch and PCM identical.\n",
                   cars[c], TICKS, batch);
        }
    CHECK(chase_frames>0);
    CHECK(!camera_cuts || checked_cuts == 6);
    plat_video_shutdown();
    return 0;
}
