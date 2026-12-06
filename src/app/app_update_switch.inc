/* Switch updater: GitHub release check, .nro beside the running homebrew,
   SHA-256, then the self-file rename. No NAND, no title install, no reboot. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include "moon_http.h"
#include "app_update_sha256.inc"

#define SUP_DIR "sdmc:/switch/moonengine"
#define SUP_NRO SUP_DIR "/moonengine.nro"
enum { SUP_IDLE, SUP_CHECKING, SUP_AVAILABLE, SUP_DOWNLOADING, SUP_READY,
       SUP_NONE, SUP_ERROR, SUP_RELAUNCH };
static volatile int sup_state = SUP_IDLE;
static app_update_release sup_release;
static char sup_status[160];
static int sup_started;

static void *sup_check_thread(void *unused)
{
    size_t n = 0;
    (void)unused;
    unsigned char *json = moon_http_get(app_update_feed(), 1 << 20, &n);
    if (!json) {
        snprintf(sup_status, sizeof sup_status, "Update check failed.");
        sup_state = SUP_ERROR;
        return NULL;
    }
    if (!app_update_parse_release_ex((char *)json, UPDATE_ASSET_SUFFIX, update_nightly,
                                     &sup_release)) {
        free(json);
        snprintf(sup_status, sizeof sup_status, "No update for Switch.");
        sup_state = SUP_NONE;
        return NULL;
    }
    free(json);
    if (!newer(sup_release.version, MOON_VERSION)) {
        snprintf(sup_status, sizeof sup_status, "Moon Engine is up to date.");
        sup_state = SUP_NONE;
        return NULL;
    }
    snprintf(sup_status, sizeof sup_status, "Update %s is available.", sup_release.version);
    sup_state = SUP_AVAILABLE;
    return NULL;
}

static void *sup_download_thread(void *unused)
{
    size_t n = 0;
    (void)unused;
    mkdir(SUP_DIR, 0755);
    sup_state = SUP_DOWNLOADING;
    unsigned char *nro = moon_http_get(sup_release.url, (size_t)sup_release.size, &n);
    if (!nro || n != sup_release.size) {
        free(nro);
        snprintf(sup_status, sizeof sup_status, "Update download failed.");
        sup_state = SUP_ERROR;
        return NULL;
    }
    const char *fresh = SUP_NRO ".new";
    FILE *f = fopen(fresh, "wb");
    size_t w = f ? fwrite(nro, 1, n, f) : 0;
    if (f)
        fclose(f);
    free(nro);
    if (w != n || !sha256_file_hex(fresh, sup_release.sha256)) {
        unlink(fresh);
        snprintf(sup_status, sizeof sup_status, "Update digest mismatch.");
        sup_state = SUP_ERROR;
        return NULL;
    }
    snprintf(sup_status, sizeof sup_status, "Update %s ready; relaunch from hbmenu.",
             sup_release.version);
    sup_state = SUP_READY;
    return NULL;
}

void app_update_begin(int auto_check)
{
    pthread_t th;
    (void)auto_check;
    if (sup_started)
        return;
    sup_started = 1;
    sup_state = SUP_CHECKING;
    if (pthread_create(&th, NULL, sup_check_thread, NULL) == 0)
        pthread_detach(th);
    else {
        snprintf(sup_status, sizeof sup_status, "Update thread failed.");
        sup_state = SUP_ERROR;
    }
}
int app_update_state(void)
{
    switch (sup_state) {
    case SUP_CHECKING: return 1;
    case SUP_AVAILABLE: return 6;
    case SUP_DOWNLOADING: return 2;
    case SUP_READY: return 3;
    case SUP_NONE: return 4;
    case SUP_ERROR: return 5;
    case SUP_RELAUNCH: return 8;
    default: return 0;
    }
}
int app_update_progress(void)
{
    if (sup_state == SUP_DOWNLOADING)
        return moon_http_progress();
    return sup_state == SUP_READY || sup_state == SUP_RELAUNCH ? 100 : 0;
}
const char *app_update_message(void) { return sup_status; }
int app_update_available(char *ver, size_t n)
{
    if (!ver || !n || (sup_state != SUP_AVAILABLE && sup_state != SUP_DOWNLOADING &&
                       sup_state != SUP_READY && sup_state != SUP_RELAUNCH))
        return 0;
    snprintf(ver, n, "%s", sup_release.version);
    return 1;
}
int app_update_download(void)
{
    pthread_t th;
    if (sup_state != SUP_AVAILABLE)
        return 0;
    sup_state = SUP_DOWNLOADING;
    if (pthread_create(&th, NULL, sup_download_thread, NULL) != 0) {
        snprintf(sup_status, sizeof sup_status, "Update thread failed.");
        sup_state = SUP_ERROR;
        return 0;
    }
    pthread_detach(th);
    return 1;
}
int app_update_apply(void)
{
    const char *fresh = SUP_NRO ".new";
    if (sup_state != SUP_READY)
        return 0;
    if (!app_update_swap_paths(SUP_NRO, fresh, SUP_NRO ".old")) {
        snprintf(sup_status, sizeof sup_status, "Update swap failed.");
        sup_state = SUP_ERROR;
        return 0;
    }
    unlink(SUP_NRO ".old");
    snprintf(sup_status, sizeof sup_status, "Update applied; relaunch from hbmenu.");
    sup_state = SUP_RELAUNCH;
    fprintf(stderr, "update: relaunch from hbmenu to apply\n");
    fflush(stderr);
    return 1;
}
void app_update_start(int enabled)
{
    if (enabled)
        app_update_begin(1);
}
const char *app_update_status(void) { return sup_state == SUP_IDLE ? NULL : sup_status; }
void app_update_finish(void) {}
