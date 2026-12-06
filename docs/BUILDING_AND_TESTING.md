# Building and testing

Run commands from the repository root. The development setup is Windows,
Visual Studio 2022 Build Tools with the C++ workload and Windows SDK, Git,
and CMake 3.20 or later. Python also needs `pycparser==3.0`
(`python -m pip install pycparser==3.0`) for native scalar physics arithmetic.
CMake fetches miniz 3.0.2, SDL2 2.30.9 and, for PC,
Khronos Vulkan-Headers v1.3.296, volk vulkan-sdk-1.3.296.0 and glslang 14.3.0;
the first configure needs network access. The Vulkan SDK is not required.
OpenGL and the experimental Vulkan renderer are selectable in the PC launcher;
see [PC graphics backends](VULKAN.md) for requirements and focused tests.

## Native application

```powershell
cmake -S . -B build-native -G "Visual Studio 17 2022" -A x64 -DMOON_RECOMP_TESTS=OFF
cmake --build build-native --config Release --target moonengine -- /m:1
.\build-native\Release\MoonEngine.exe "C:/discs/GT4.iso"
```

Replace the path with your own dump. NTSC-U SCUS-97328 v2.00 is the reference
edition; other revisions are not equally validated. With no disc argument
the program opens the launcher. `--save-dir <folder>` selects another storage
directory. Movie playback uses FFmpeg: put `ffmpeg` on PATH or set the
`MOON_FFMPEG` CMake cache entry to its executable.

Building only `moonengine` does not build all test programs. Build the default
target before running the registered suite:

```powershell
cmake --build build-native --config Release -- /m:1
ctest --test-dir build-native -C Release -N
ctest --test-dir build-native -C Release --output-on-failure
```

`-N` lists tests without running them. Registration depends on options and
local files. An omitted test has not passed.

## Linux

GCC or Clang, CMake 3.20+, and the OpenGL development libraries; SDL2 and miniz are
fetched by CMake, so the first configure needs network access. Movies and custom
music are decoded **in-process** by the pinned libav archives built from
`tools/build_libav.sh` — no `ffmpeg` program is needed or looked for on Linux.
Python 3 drives the application tests (`MOON_PYTHON`) and the replay-math generator
needs `pycparser`; the original-code oracles additionally need `rabbitizer`.

The whole sequence is in `tools/build_linux.sh` (build directory as the first
argument, defaults to `build-native`; `--no-tests` skips ctest):

```bash
tools/build_linux.sh                 # libav, configure, build, test
tools/build_linux.sh build-native    # same, explicit build dir
```

By hand, it is these four steps. Step 1 is not optional: without the archives,
`MOON_LINKED_MOVIES` is off and CMake compiles the movie stub instead.

```bash
tools/build_libav.sh linux          # pinned libav for this host, idempotent
cmake -S . -B build-native -DCMAKE_BUILD_TYPE=Release \
      -DPython3_EXECUTABLE="$(command -v python3)"
cmake --build build-native -j4
ctest --test-dir build-native -j4
./build-native/MoonEngine "path/to/GT4.iso"
```

A configure that reports `Movies: in-process libav from .../build/libav/linux/lib`
has linked them; a configure with `MOON_LINKED_MOVIES=ON` but missing archives stops
with an error instead of quietly dropping movies.

Measured 2026-10-20 (Ubuntu 24.04, GCC 13.3.0, CMake 3.28.3, in-process libav):
every target builds and `ctest` reports **252/258 passing** without a disc. The
engine opens the NTSC-U v2.00 image and draws the arcade menu.
`-DMOON_TEST_DISC=<image>` registers the disc-based tests on Linux exactly as on
Windows.

Tests need a display. With no `DISPLAY`/`WAYLAND_DISPLAY`, `tools/build_linux.sh`
runs `ctest` under `xvfb-run`; that is enough for every OpenGL and Vulkan case on
software Mesa. The six `deko_*` tests (the Switch renderer) still fail there with
`Could not create GL context: GLXBadFBConfig` — they want the Switch's deko3d
shader path, not a desktop GL context.

Known limits: the standalone disc-preparation launcher is still Windows-only (`Standalone
preparation currently requires Windows. Pass the ISO on the command line.`), and
`-DMOON_RECOMP_TESTS=ON` has not been exercised on this host. The tests and probes call
`_putenv_s()` unguarded; `src/platform/common/msvc_compat.h` maps that onto the POSIX call
(as MSVC does, an empty value removes the variable) and `CMakeLists.txt` force-includes it
on non-Windows builds only.

## Disc integration tests

Synthetic unit tests create their own inputs. Disc tests load real scripts,
tables and assets. Set `MOON_TEST_DISC` to register those tests:

```powershell
cmake -S . -B build-native -DMOON_TEST_DISC="C:/discs/GT4.iso"
cmake --build build-native --config Release -- /m:1
ctest --test-dir build-native -C Release --output-on-failure
```

Some presentation tests open windows or require OpenGL. Python application
tests also depend on `MOON_PYTHON`. Consult the relevant `add_test` and
conditions in `CMakeLists.txt` before selecting a subset with `ctest -R`.

## Intentional negative cases

A negative case changes a value, drops a layer or disables required behavior.
The comparator must reject it. Many are registered with `WILL_FAIL TRUE`:
an ordinary nonzero exit status is expected, so CTest reports success when
the comparison rejects the corrupted case. If it exits successfully, CTest
reports failure. A crash or timeout is not a valid negative result.

Run the positive case too and inspect diagnostics. Together they show that
the check detects an intentional error rather than merely failing to run.

## Optional original-code oracles

The game does not need the original-code reference runtime. Oracle development
needs Python with the recompiler dependencies (including `rabbitizer`), the
user's unpacked CORE.GT4 and local `splat/asm/core/text.s` output for targets
that depend on disassembly.

```powershell
python tools/unpack_core.py "C:/discs/GT4.iso"
cmake -S . -B build-oracle -G "Visual Studio 17 2022" -A x64 -DMOON_RECOMP_TESTS=ON -DMOON_PYTHON="C:/Python/python.exe" -DMOON_TEST_DISC="C:/discs/GT4.iso"
```

Unpacking writes `extracted/core.bin` and `extracted/core.elf`; it does not
generate disassembly. See [CORE.GT4](analysis/CORE_FORMAT.md) for local analysis
setup and [physics](notes/analysis/PHYSICS.md) for snapshot comparisons. Isolated
oracles can also build controlled inputs without RAM captures.

A small original-code test example:

```powershell
cmake --build build-oracle --config Release --target photo_film_oracle -- /m:1
ctest --test-dir build-oracle -C Release -R "^photo_film_(format|format_negative)$" --output-on-failure
```

Many oracles need both the disc and `core.bin`. Some tests register when
`core.bin` exists even without `MOON_RECOMP_TESTS`. Use separate directories
for native and oracle builds. Generated C, disc dumps, disassembly and
captures must never be committed or shipped.

The [fidelity record](FIDELITY.md) states each comparison's scope and tolerance.
A passing oracle does not certify every possible race or rendered frame.

## Release builds: Android APK (Linux host)

CURL is the HTTP transport behind `moon_http_get`: GitHub release checks and
asset downloads (`app_update_*`) and the launcher's music downloader. On
Android the NDK has no libcurl. The build uses the platform HTTP stack instead:
`src/app/moon_http_android.c` calls `GameActivity.httpGet`, a Java
`HttpURLConnection` with the app's INTERNET permission. No CURL is linked on
Android and the update check/download keep working. (The music downloader's
ffmpeg child process is not available on Android and returns an error.)

Exact working command (Gradle 8.13, JDK 21, SDK 36, NDK 27.2):

```bash
cd /home/or/moonengine
JAVA_HOME=/usr/lib/jvm/java-21-openjdk-amd64 \
ANDROID_HOME=$HOME/android-sdk \
ANDROID_SDK_ROOT=$HOME/android-sdk \
$HOME/gradle/gradle-8.13/bin/gradle --no-daemon -p android \
  -PmoonSdl=$PWD/build/android-deps/sdl2-src \
  -PmoonPython=$(which python3) :app:assembleDebug
```

`android/app/build.gradle` reads `MOON_VERSION` from the root `CMakeLists.txt`
(`0.5.1`) and writes it as `versionName`.

Artifact:

```
android/app/build/outputs/apk/debug/app-debug.apk
size   10295511
sha256 05af4083cca7d943f777219e12a533e1dc396eb516713b2477df061c30e4b036
aapt dump badging ... | grep versionName
versionName='0.5.1'
```

## Release builds: Switch NRO (Docker on Linux)

The devkitPro image does not ship pycparser, which `cmake/ReplayMath.cmake`
requires. Install the Debian package inside the same container invocation:

```bash
docker run --rm -v /home/or/moonengine:/src \
  -v /mnt/ssd/moon-switch-build-fresh:/build -w /src \
  devkitpro/devkita64 bash -lc '
    apt-get update -qq &&
    apt-get install -y -qq python3-pycparser >/dev/null &&
    cmake -S /src -B /build -DCMAKE_TOOLCHAIN_FILE=/src/cmake/Switch.cmake &&
    cmake --build /build -j4'
```

The package is `python3-pycparser` (Debian bookworm, version 2.21; the CMake
check only needs the import). The resulting NRO is copied to the release path:

```
/mnt/ssd/moon-switch-build/MoonEngine.nro
size   29130605
sha256 54a13df0e5dd2aceebafcc8b9cab1e8c9897ce9697f15ded24c5015dd6c6c2c6
strings -a ... | grep 0.5.1
0.5.1
v0.5.1 dev
```

Switch-specific build fixes in this pass: `hud_font.c` is in the Switch launcher
sources; the deko path supplies `plat_video_view_rect` and a no-op
`r3d_mesh_update_bounds`; the AI-lab mouse/trail overlays and the child-process
music downloader are not compiled for Switch.

## Linux regression after the platform work

```bash
cmake --build build-linux --target MoonEngine -j4
MOON_RACE_FRAME_SHOT=/tmp/g34_update2_normal.png MOON_RACE_FRAME_AT=600 \
  timeout 300 xvfb-run -a ./build-linux/MoonEngine \
  "/mnt/ssd/gt4/Gran Turismo 4 (USA) (v2.00).iso" --drive \
  --race-course tsukuba --race-car ka_01 --config-file /tmp/base.cfg \
  --window 1280x720 --bench-frames 620
# differing_pixels 0 max 0; 0 lab lines
```

## Windows build (MSVC / VS2019 BuildTools)

The shared tree no longer includes `<unistd.h>` from Windows-reachable files.
`music_library_ui.inc` uses `fopen` for its existence checks; `music_library.c`
dropped an unused include. The remaining POSIX sites are platform-gated:
`launcher_prints.inc` (fork/waitpid/readlink under `#ifndef _WIN32`; Windows
uses CreateProcess/GetModuleFileNameW), `discord_presence.c` (non-Windows
branch only), `launcher_ui.c` (non-Windows branch only; the Linux tar/update
worker is `#ifndef _WIN32`), and `app_update_linux.inc` (included only by the
Linux branch of `app_update.c`; Windows uses `app_update_win.inc`).

Exact chain (run from a normal cmd, not PowerShell):

```bat
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat"

cmake -S C:\MoonEngine-src -B C:\MoonEngine-build ^
  -G "Visual Studio 16 2019" -A x64 ^
  -DPython3_EXECUTABLE=C:\Python313\python.exe

cmake --build C:\MoonEngine-build --config Release --target MoonEngine -j 4
```

The produced binary is `C:\MoonEngine-build\Release\MoonEngine.exe`.
