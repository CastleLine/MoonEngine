# Auto-update — first version with auto-update

The studio INFO rows and the startup popup use one interface on every
platform:

```
app_update_begin(int auto)
app_update_channel() / app_update_set_channel(int)
app_update_state() / app_update_progress() / app_update_message()
app_update_available(ver, n) / app_update_download() / app_update_apply()
app_update_final_text()
```

States: 0 idle, 1 checking, 2 downloading, 3 ready, 4 none, 5 error,
6 available, **7 needs user confirmation (Android)**, **8 needs relaunch
(Windows/Switch)**. A platform that needs the user or a relaunch reports 7/8;
it never reports a silent success.

## Linux

`src/app/app_update_linux.inc` is the existing libcurl + miniz + tar path.
`app_update_apply()` performs the `.moon-new` sweep; the studio Restart action
still does the running-exe rename + `execv` and restores the old binary if the
new one cannot start.

Fake-feed run (local HTTP server, fake newer release, copied engine):

```
update: state checking
update: state available 9.9.9
update: state downloading 0%
update: state downloading 100%
update: state ready 9.9.9
```

The fake asset is text, so the restart `execv` cannot run it; the code restores
the original exe and the `.moon-new` stays for inspection. The host test
`app_update_swap` proves the rename order and rollback:

```
app_update_swap: android uri/mime ok; swap order ok; sha256 ok
```

## Windows

`src/app/app_update_win.inc` is the WinHTTP + miniz zip path. The download
goes to `%LOCALAPPDATA%\MoonEngine\update` through the release digest, staged
as `*.moon-new`. `app_update_start()` applies a previous download with
`sweep(1)` before the window opens, then removes the old binary/list. No child
processes, no PowerShell. `app_update_apply()` reports state 8 ("Restart
MoonEngine to apply"); the actual swap is the next launch.

Host proof: `app_update_swap` exercises the same target -> old, fresh ->
target order and the rollback (the Windows `sweep` uses `MoveFileExW` for the
same two steps). **Untested on Windows hardware:** the actual WinHTTP download,
zip unpack, and before-window swap. The old cross-build directory in
`/mnt/ssd/vulcan4-win` has no current `moonengine` target, so no Windows exe
was rebuilt in this pass.

## Android

`src/app/app_update_android.inc` checks the GitHub API through the platform
HTTP stack (`moon_http_android.c` -> `GameActivity.httpGet`, Java
`HttpURLConnection`; no libcurl in the APK), downloads the APK into the app
cache, and calls `GameActivity.installApk(path, sha256)`.
The Java method verifies SHA-256, builds a FileProvider
`content://org.moonengine.android.fileprovider/<name>` URI, and starts
`ACTION_VIEW` with `application/vnd.android.package-archive`. The native side
prints:

```
update: apk staged /data/user/0/org.moonengine.android/cache/moonengine-update/moonengine-update.apk
```

and the state becomes **7**. Android always shows its install confirmation;
this build never claims a silent install. `ApkFileProvider` and the manifest
provider entry are in `android/app/src/main`.

Host proof: `app_update_swap` asserts the URI and MIME:

```
app_update_swap: android uri/mime ok; swap order ok; sha256 ok
```

**Untested:** APK rebuild (no Gradle wrapper/binary on this host), emulator
run, and the real Android installer confirmation. The existing
`android/app/build/outputs/apk/debug/app-debug.apk` predates these Java
changes.

## Switch

`src/app/app_update_switch.inc` checks the GitHub API, downloads the `.nro`
beside the running homebrew under `sdmc:/switch/moonengine/`, verifies SHA-256
with `app_update_sha256.inc`, writes `moonengine.nro.new`, then renames it over
`moonengine.nro` with the shared swap order. It prints:

```
update: relaunch from hbmenu to apply
```

and reports state **8**. No NAND, no title install, no reboot.

Host proof: the same `app_update_swap` test covers the rename order and
rollback; it also checks the SHA-256 against the `abc` vector
(`ba7816bf…20015ad`). **Untested:** NRO build (no devkitPro toolchain here) and
the on-console SD rename.

## Vanilla

Vanilla A/B after these changes: **0 differing pixels, 0 lab lines**.

## Verification commands run

```
cmake --build build-linux --target MoonEngine app_update_swap_tests app_update_tests -j4
./build-linux/app_update_swap_tests
# app_update_swap: android uri/mime ok; swap order ok; sha256 ok
./build-linux/app_update_tests
# app_update_parse: ok

# Windows include syntax (MinGW headers, no link):
x86_64-w64-mingw32-gcc -fsyntax-only -D_WIN32 -DMOON_DEV_BUILD=1 \
  -DMOON_UPDATE_FORCE -Iinclude -Isrc/app -Ibuild-merge/generated \
  -Ibuild-merge/_deps/miniz-src -Ibuild-merge/_deps/miniz-build src/app/app_update.c
# exit 0

# Android include syntax (NDK 27.2 clang):
aarch64-linux-android35-clang -fsyntax-only -D__ANDROID__ -DMOON_DEV_BUILD=1 \
  -Ibuild/android-deps/sdl2-src/include -I<ndk>/sysroot/usr/include \
  -Iinclude -Isrc/app -Ibuild-merge/generated src/app/app_update.c
# exit 0

# Android Java compile (android.jar + SDL Java):
javac -cp /home/or/android-sdk/platforms/android-36/android.jar -d /tmp/java-check \
  <sdl-java> android/app/src/main/java/org/moonengine/android/*.java
# exit 0

# Switch include syntax (host gcc, no console):
gcc -fsyntax-only -D__SWITCH__ -DMOON_DEV_BUILD=1 -Iinclude -Isrc/app \
  -Ibuild-merge/generated src/app/app_update.c
# exit 0
```

The fake-feed Linux run used a copied engine under `/tmp/moon-update-run3` and a
local Python HTTP server. It reached checking → available → downloading 0/100 →
ready. The fake `MoonEngine` asset was text, so the restart `execv` could not
run it; the code restored the old exe. The swap itself is proved by
`app_update_swap`.
