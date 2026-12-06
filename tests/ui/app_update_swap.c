/* Host proof for the shared updater steps: Android URI/MIME, the rename
   order used by the Linux/Switch swap, and the SHA-256 used by the Switch. */
#include "app_update.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "app_update_sha256.inc"
#include <sys/stat.h>
#include <unistd.h>

static int write_file(const char *path, const char *text)
{
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    int ok = fwrite(text, 1, strlen(text), f) == strlen(text);
    fclose(f);
    return ok;
}
static int read_file(const char *path, char *out, size_t n)
{
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    size_t got = fread(out, 1, n - 1, f);
    fclose(f);
    out[got] = 0;
    return 1;
}
int main(void)
{
    char uri[256], mime[128];
    if (!app_update_android_intent("/data/cache/moonengine-update/moonengine-update.apk",
                                   "org.moonengine.android.fileprovider", uri, sizeof uri,
                                   mime, sizeof mime)) {
        fprintf(stderr, "android intent helper failed\n");
        return 1;
    }
    if (strcmp(uri, "content://org.moonengine.android.fileprovider/moonengine-update.apk") ||
        strcmp(mime, "application/vnd.android.package-archive")) {
        fprintf(stderr, "android uri/mime wrong: %s %s\n", uri, mime);
        return 1;
    }
    char dir[] = "/tmp/moon-update-swap-XXXXXX";
    if (!mkdtemp(dir)) return 1;
    char target[256], fresh[256], old[256], got[32];
    snprintf(target, sizeof target, "%s/moonengine.nro", dir);
    snprintf(fresh, sizeof fresh, "%s/moonengine.nro.new", dir);
    snprintf(old, sizeof old, "%s/moonengine.nro.old", dir);
    if (!write_file(target, "old") || !write_file(fresh, "new") ||
        !app_update_swap_paths(target, fresh, old) || !read_file(target, got, sizeof got) ||
        strcmp(got, "new") || !read_file(old, got, sizeof got) || strcmp(got, "old")) {
        fprintf(stderr, "swap order failed\n");
        return 1;
    }
    if (!write_file(target, "keep") || app_update_swap_paths(target, fresh, old) ||
        !read_file(target, got, sizeof got) || strcmp(got, "keep")) {
        fprintf(stderr, "swap rollback failed\n");
        return 1;
    }
    char shafile[256];
    snprintf(shafile, sizeof shafile, "%s/abc", dir);
    write_file(shafile, "abc");
    if (!sha256_file_hex(shafile, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")) {
        fprintf(stderr, "sha256 vector failed\n");
        return 1;
    }
    unlink(target); unlink(fresh); unlink(old); unlink(shafile); rmdir(dir);
    printf("app_update_swap: android uri/mime ok; swap order ok; sha256 ok\n");
    return 0;
}
