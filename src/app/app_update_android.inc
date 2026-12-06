/* Android updater: GitHub release check, APK into cache, then the system
   installer through a FileProvider content:// URI. The user always confirms. */
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <SDL.h>
#include <SDL_system.h>
#include <jni.h>
#include "moon_http.h"

enum { AUP_IDLE, AUP_CHECKING, AUP_AVAILABLE, AUP_DOWNLOADING, AUP_READY,
       AUP_NONE, AUP_ERROR, AUP_CONFIRM };
static volatile int aup_state = AUP_IDLE;
static app_update_release aup_release;
static char aup_status[160], aup_apk[1200];
static int aup_started;

static int aup_cache_dir(char *out, size_t n)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (!env || !activity)
        return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID mid = cls ? (*env)->GetMethodID(env, cls, "getCacheDir", "()Ljava/io/File;") : NULL;
    jobject file = mid ? (*env)->CallObjectMethod(env, activity, mid) : NULL;
    jclass fcls = file ? (*env)->GetObjectClass(env, file) : NULL;
    jmethodID path = fcls ? (*env)->GetMethodID(env, fcls, "getAbsolutePath",
                                                "()Ljava/lang/String;") : NULL;
    jstring js = path ? (jstring)(*env)->CallObjectMethod(env, file, path) : NULL;
    const char *s = js ? (*env)->GetStringUTFChars(env, js, NULL) : NULL;
    int ok = s && strlen(s) + 32 < n;
    if (ok)
        snprintf(out, n, "%s/moonengine-update", s);
    if (s)
        (*env)->ReleaseStringUTFChars(env, js, s);
    if (js)
        (*env)->DeleteLocalRef(env, js);
    if (fcls)
        (*env)->DeleteLocalRef(env, fcls);
    if (file)
        (*env)->DeleteLocalRef(env, file);
    if (cls)
        (*env)->DeleteLocalRef(env, cls);
    return ok;
}

static int aup_install(const char *path, const char *sha)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    if (!env || !activity)
        return 0;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID mid = cls ? (*env)->GetMethodID(env, cls, "installApk",
                                              "(Ljava/lang/String;Ljava/lang/String;)Z") : NULL;
    jstring jp = (*env)->NewStringUTF(env, path);
    jstring js = (*env)->NewStringUTF(env, sha ? sha : "");
    jboolean ok = mid && jp && js && (*env)->CallBooleanMethod(env, activity, mid, jp, js);
    if (js)
        (*env)->DeleteLocalRef(env, js);
    if (jp)
        (*env)->DeleteLocalRef(env, jp);
    if (cls)
        (*env)->DeleteLocalRef(env, cls);
    return ok != 0;
}

static void *aup_check_thread(void *unused)
{
    size_t n = 0;
    (void)unused;
    unsigned char *json = moon_http_get(app_update_feed(), 1 << 20, &n);
    if (!json) {
        snprintf(aup_status, sizeof aup_status, "Update check failed.");
        aup_state = AUP_ERROR;
        return NULL;
    }
    if (!app_update_parse_release_ex((char *)json, UPDATE_ASSET_SUFFIX, update_nightly,
                                     &aup_release)) {
        free(json);
        snprintf(aup_status, sizeof aup_status, "No update for Android.");
        aup_state = AUP_NONE;
        return NULL;
    }
    free(json);
    if (!newer(aup_release.version, MOON_VERSION)) {
        snprintf(aup_status, sizeof aup_status, "Moon Engine is up to date.");
        aup_state = AUP_NONE;
        return NULL;
    }
    snprintf(aup_status, sizeof aup_status, "Update %s is available.", aup_release.version);
    aup_state = AUP_AVAILABLE;
    return NULL;
}

static void *aup_download_thread(void *unused)
{
    size_t n = 0;
    char dir[1200], path[1400];
    (void)unused;
    if (!aup_cache_dir(dir, sizeof dir)) {
        snprintf(aup_status, sizeof aup_status, "Update cache unavailable.");
        aup_state = AUP_ERROR;
        return NULL;
    }
    mkdir(dir, 0700);
    snprintf(path, sizeof path, "%s/moonengine-update.apk", dir);
    aup_state = AUP_DOWNLOADING;
    unsigned char *apk = moon_http_get(aup_release.url, (size_t)aup_release.size, &n);
    if (!apk || n != aup_release.size) {
        free(apk);
        snprintf(aup_status, sizeof aup_status, "Update download failed.");
        aup_state = AUP_ERROR;
        return NULL;
    }
    FILE *f = fopen(path, "wb");
    size_t w = f ? fwrite(apk, 1, n, f) : 0;
    if (f)
        fclose(f);
    free(apk);
    if (w != n) {
        unlink(path);
        snprintf(aup_status, sizeof aup_status, "Update write failed.");
        aup_state = AUP_ERROR;
        return NULL;
    }
    snprintf(aup_apk, sizeof aup_apk, "%s", path);
    snprintf(aup_status, sizeof aup_status, "Update %s ready; confirm the install.",
             aup_release.version);
    aup_state = AUP_READY;
    return NULL;
}

void app_update_begin(int auto_check)
{
    pthread_t th;
    (void)auto_check;
    if (aup_started)
        return;
    aup_started = 1;
    aup_state = AUP_CHECKING;
    if (pthread_create(&th, NULL, aup_check_thread, NULL) == 0)
        pthread_detach(th);
    else {
        snprintf(aup_status, sizeof aup_status, "Update thread failed.");
        aup_state = AUP_ERROR;
    }
}
int app_update_state(void)
{
    switch (aup_state) {
    case AUP_CHECKING: return 1;
    case AUP_AVAILABLE: return 6;
    case AUP_DOWNLOADING: return 2;
    case AUP_READY: return 3;
    case AUP_NONE: return 4;
    case AUP_ERROR: return 5;
    case AUP_CONFIRM: return 7;
    default: return 0;
    }
}
int app_update_progress(void)
{
    if (aup_state == AUP_DOWNLOADING)
        return moon_http_progress();
    return aup_state == AUP_READY || aup_state == AUP_CONFIRM ? 100 : 0;
}
const char *app_update_message(void) { return aup_status; }
int app_update_available(char *ver, size_t n)
{
    if (!ver || !n || (aup_state != AUP_AVAILABLE && aup_state != AUP_DOWNLOADING &&
                       aup_state != AUP_READY && aup_state != AUP_CONFIRM))
        return 0;
    snprintf(ver, n, "%s", aup_release.version);
    return 1;
}
int app_update_download(void)
{
    pthread_t th;
    if (aup_state != AUP_AVAILABLE)
        return 0;
    aup_state = AUP_DOWNLOADING;
    if (pthread_create(&th, NULL, aup_download_thread, NULL) != 0) {
        snprintf(aup_status, sizeof aup_status, "Update thread failed.");
        aup_state = AUP_ERROR;
        return 0;
    }
    pthread_detach(th);
    return 1;
}
int app_update_apply(void)
{
    if (aup_state != AUP_READY)
        return 0;
    fprintf(stderr, "update: apk staged %s\n", aup_apk);
    fflush(stderr);
    if (!aup_install(aup_apk, aup_release.sha256)) {
        snprintf(aup_status, sizeof aup_status, "Installer hand-off failed.");
        aup_state = AUP_ERROR;
        return 0;
    }
    snprintf(aup_status, sizeof aup_status, "Confirm the install in Android.");
    aup_state = AUP_CONFIRM;
    return 1;
}
void app_update_start(int enabled)
{
    if (enabled)
        app_update_begin(1);
}
const char *app_update_status(void) { return aup_state == AUP_IDLE ? NULL : aup_status; }
void app_update_finish(void) {}
