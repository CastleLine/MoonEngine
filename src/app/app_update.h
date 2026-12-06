#ifndef MOON_APP_UPDATE_H
#define MOON_APP_UPDATE_H
#include <stddef.h>
/* P: stable builds check the project's GitHub releases for a newer version
   (Windows). Nothing in the game reads this. Dev builds never check.

   start: removes what a previous update left behind, then, when enabled, looks
   up the latest release in the background; a newer one is downloaded, its
   SHA-256 checked against the release's digest and its files unpacked beside
   the program as *.moon-new. finish (at quit): the unpacked files replace the
   program's, the running ones renamed *.moon-old (removed on the next start).
   status: a short line for the home screen, or NULL when there is nothing to say. */
void app_update_start(int enabled);
const char *app_update_status(void);
void app_update_finish(void);
/* which feed the studio reads: 0 = stable (never a pre-release), 1 = nightly */
void app_update_set_channel(int nightly);
int app_update_channel(void);
const char *app_update_feed(void);
/* the platform's final step after a ready update, e.g. "Restart to finish" */
const char *app_update_final_text(void);

/* Exposed for tests: the release JSON reduced to what the update needs. */
typedef struct {
    char version[32], url[1024], sha256[65];
    unsigned long long size;
} app_update_release;
int app_update_parse_release(const char *json, const char *asset_suffix, app_update_release *out);
/* same, but a nightly feed may answer with a pre-release */
int app_update_parse_release_ex(const char *json, const char *asset_suffix, int allow_prerelease,
                                app_update_release *out);
/* async job for the studio: 0 idle, 1 checking, 2 downloading, 3 ready,
   4 none, 5 error, 6 available, 7 needs user confirmation (Android),
   8 needs relaunch (Windows/Switch). */
void app_update_begin(int auto_check);
int app_update_state(void);
int app_update_progress(void);
const char *app_update_message(void);
int app_update_available(char *ver, size_t n);
int app_update_download(void);
/* Apply the ready update. Returns 1 when the platform accepted the step; the
   state machine reports NEEDS_RESTART (8) or NEEDS_CONFIRM (7) instead of a
   silent success when the user/system still has to act. */
int app_update_apply(void);
/* Exposed for host tests: Android URI/MIME and the POSIX swap order. */
int app_update_android_intent(const char *apk_path, const char *authority, char *uri,
                              size_t uri_n, char *mime, size_t mime_n);
#ifndef _WIN32
int app_update_swap_paths(const char *target, const char *fresh, const char *old);
#endif
#endif
