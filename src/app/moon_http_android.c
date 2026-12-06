/* Android transport: the same moon_http_get API, over Java HttpURLConnection.
   No libcurl in the APK; GitHub checks/downloads and the music downloader use
   the platform HTTP stack with the app's INTERNET permission. */
#include "moon_http.h"
#include <SDL.h>
#include <SDL_system.h>
#include <jni.h>
#include <stdlib.h>
#include <string.h>

static volatile int android_progress = -1;
int moon_http_progress(void) { return android_progress; }
void moon_http_reset_progress(void) { android_progress = -1; }

unsigned char *moon_http_get(const char *url, size_t limit, size_t *got)
{
    JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    unsigned char *out = NULL;
    if (!env || !activity || !url || !got)
        return NULL;
    jclass cls = (*env)->GetObjectClass(env, activity);
    jmethodID mid = cls ? (*env)->GetMethodID(env, cls, "httpGet", "(Ljava/lang/String;I)[B")
                        : NULL;
    jstring ju = (*env)->NewStringUTF(env, url);
    jbyteArray arr = mid && ju ? (jbyteArray)(*env)->CallObjectMethod(env, activity, mid, ju,
                                                                     (jint)limit)
                               : NULL;
    if (arr) {
        jsize n = (*env)->GetArrayLength(env, arr);
        if (n >= 0 && (size_t)n <= limit) {
            out = malloc((size_t)n + 1);
            if (out) {
                (*env)->GetByteArrayRegion(env, arr, 0, n, (jbyte *)out);
                out[n] = 0;
                *got = (size_t)n;
                android_progress = 100;
            }
        }
        (*env)->DeleteLocalRef(env, arr);
    }
    if (ju)
        (*env)->DeleteLocalRef(env, ju);
    if (cls)
        (*env)->DeleteLocalRef(env, cls);
    return out;
}
