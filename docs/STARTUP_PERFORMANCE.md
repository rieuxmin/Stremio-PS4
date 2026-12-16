# Startup measurement

Startup logs report elapsed wall time from `main` through the first
`platform::present()` return, including platform initialization. They also
break out renderer, settings/profile, HTTP, session, initial refresh
scheduling, fonts, updater, first-screen preparation/cache warning, first
frame work and present. The first-screen preparation interval starts after
the updater log and includes stack/setup work as well as the cache check.
These are not all independent: a signed-in refresh runs asynchronously while
fonts load, and its scheduling time does not measure network completion.

The first present return is not proof of pixels reaching the display or the
home catalogue being populated. It excludes process/OS launch before `main`;
present may wait for frame pacing or vsync. Account, addon, image and network
work can continue afterwards. The existing `startup sync` logs measure some
account responses, not complete visual readiness. Never publish session keys
or private account data from logs.

## Desktop application

Build a development desktop executable as described in `BUILDING.md`. Use a
new, isolated `STREMIO_PS4_DATA` directory, a fixed window size, and a scripted
exit, for example:

```sh
mkdir startup-measure-data
STREMIO_PS4_DATA="$PWD/startup-measure-data" \
STREMIO_PS4_WINDOW=1280x720 STREMIO_PS4_SCRIPT="wait 10; quit" \
  build/stremio_ps4 2>&1 | grep 'startup:'
```

The signed-out screen starts a real login request; demo mode also fetches an
addon manifest. Run with a controlled network and do not sign in to a real
account for a disposable benchmark. Compare the same build configuration,
data/cache contents, display backend, window size and network conditions.
Run multiple fresh processes, report median and range, and distinguish warm
filesystem/shader caches from cold starts. Do not clear the user's real cache
or copy credentials. Signed-in measurements require a separately controlled
account and should be reported separately.

For an SDL build with an offscreen-capable EGL driver, the standalone harness
runs fresh processes without a display server. It requires a development
executable because it uses scripted exit, and creates a new data directory
that must not already exist:

```sh
python3 tests/benchmark_startup_desktop.py build/stremio_ps4 startup-signed-out --runs 11
python3 tests/benchmark_startup_desktop.py build/stremio_ps4 startup-demo --demo --runs 11
```

It requests software rendering, disables Mesa's shader cache, and uses an
offscreen 1280x720 window. The driver may reject software rendering; verify
the renderer on the test machine rather than assuming it. A script-driven
exit bounds each run; the harness stops the process after the measured event.
The times are from immediately before process launch to receipt of the log
line, so include OS loader and logging overhead. In demo mode, the second
event is the first nonempty network catalog applied to the model, not its
display or all catalogs completing. Demo uses a synthetic library and a real
addon manifest/catalog; it does not exercise signed-in account sync. Network
failures or timeouts cause the benchmark to fail rather than report success.

On an i7-7700K Linux desktop, with an existing Debug/dev executable, SDL
offscreen and Mesa 26.2.3 (executable SHA-256
`deef7f8881c8869204aeb6655994149a5351bb7e1891b5a7f3ffb50e1b1c011a`),
11 isolated signed-out runs reached the first
frame log in median 557.1 ms (497.8–588.3 ms). Eleven demo runs reached the
first frame in 563.1 ms (527.1–664.6 ms) and the first nonempty catalog in
883.3 ms (828.8–1085.1 ms). The Mesa EGL driver warned that it could not
force software rendering because a hardware device was selected; these are
not software-only or PS4 measurements. Filesystem caches were warm and
network responses uncontrolled. No baseline/sync-overlap comparison was made:
demo's sync is not the signed-in account flow, and no controlled signed-in
baseline was measured.

## CPU-only font-load baseline

This smaller harness uses the actual `Font::load` and bundled fonts with
default sizes and a stub texture upload. It checks fallback files and creates
the six CPU atlases; it does **not** create a GL context, upload textures,
render glyphs, initialize the application, or measure PS4 startup. Run from
the project root with a C++17 compiler, pkg-config, FreeType, HarfBuzz and
GLES headers installed:

```sh
mkdir startup-benchmark-work
TMPDIR="$PWD/startup-benchmark-work" g++ -O2 -std=c++17 \
  -ffunction-sections -fdata-sections tests/benchmark_startup_fonts.cpp \
  src/render/font.cpp -Wl,--gc-sections \
  $(pkg-config --cflags --libs freetype2 harfbuzz glesv2) \
  -o startup-benchmark-work/font-bench
for i in $(seq 1 11); do startup-benchmark-work/font-bench; done
```

Each run is a new process; subsequent runs normally have warm file caches.
Remove only the benchmark directory you created when finished. On an
i7-7700K Linux desktop, two consecutive 11-run samples of the unchanged font
implementation yielded medians of 14.400 ms (12.935–17.408 ms) and
13.232 ms (12.474–14.910 ms). This spread is not evidence of an improvement.
No PS4 timing comparison was available in that run.
