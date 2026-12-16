#!/bin/bash
# Stremio PS4: one entry point for all builds. See BUILDING.md.
#
#   ./build.sh ps4            PS4 package, built inside Docker/Podman (reproducible)
#   ./build.sh ps4 --local    PS4 package with a locally installed toolchain
#   ./build.sh desktop        desktop build (SDL2 + FFmpeg), for development
#   ./build.sh desktop --dev  same, with developer tools (demo session, scripts)
#   ./build.sh test           unit tests (no window, network or PS4 needed)
#   ./build.sh clean          remove build outputs (keeps the FFmpeg and HarfBuzz builds)
set -euo pipefail
cd "$(dirname "$0")"

target=${1:-ps4}
mode=${2:-}

case "$target" in
ps4)
	if [ "$mode" = "--local" ]; then
		# Auto-detect OpenOrbis toolchain if unset or set to a placeholder path
		if [ -z "${OO_PS4_TOOLCHAIN:-}" ] || [ ! -d "${OO_PS4_TOOLCHAIN:-}" ]; then
			for candidate in "$HOME/Documents/OpenOrbis/PS4Toolchain" "/opt/OpenOrbis/PS4Toolchain"; do
				if [ -d "$candidate" ]; then
					export OO_PS4_TOOLCHAIN="$candidate"
					echo "Auto-detected OO_PS4_TOOLCHAIN=$OO_PS4_TOOLCHAIN"
					break
				fi
			done
		fi
		: "${OO_PS4_TOOLCHAIN:?Set OO_PS4_TOOLCHAIN to the OpenOrbis PS4Toolchain folder}"
		export DOTNET_SYSTEM_GLOBALIZATION_INVARIANT=1

		# Ensure OpenSSL 1.1 (libssl.so.1.1) is available for .NET Core PkgTool.Core
		SSL_DIR="$HOME/.cache/stremio_ps4_openssl11/usr/lib/x86_64-linux-gnu"
		if [ ! -f "$SSL_DIR/libssl.so.1.1" ]; then
			EXISTING_SSL=$(find /usr/lib /usr/local/lib "$HOME" /opt -name "libssl.so.1.1" 2>/dev/null | head -n 1 || true)
			if [ -n "$EXISTING_SSL" ]; then
				SSL_DIR=$(dirname "$EXISTING_SSL")
			else
				echo "Fetching OpenSSL 1.1 runtime for PkgTool.Core..."
				mkdir -p "$HOME/.cache/stremio_ps4_openssl11"
				curl -fsSL -o /tmp/libssl1.1.deb http://archive.ubuntu.com/ubuntu/pool/main/o/openssl/libssl1.1_1.1.1f-1ubuntu2.24_amd64.deb
				python3 -c '
import os, tarfile, io
with open("/tmp/libssl1.1.deb", "rb") as f: data = f.read()
pos = 8
while pos < len(data):
    name = data[pos:pos+16].decode("ascii", "ignore").strip().rstrip("/")
    size = int(data[pos+48:pos+58].decode("ascii", "ignore").strip() or "0")
    pos += 60
    if name.startswith("data.tar"):
        with tarfile.open(fileobj=io.BytesIO(data[pos:pos+size]), mode="r:*") as tf:
            tf.extractall(os.path.expanduser("~/.cache/stremio_ps4_openssl11"))
        break
    pos += size + (size % 2)
'
				rm -f /tmp/libssl1.1.deb
			fi
		fi
		export LD_LIBRARY_PATH="${SSL_DIR}:${LD_LIBRARY_PATH:-}"

		chmod +x tools/*.sh 2>/dev/null || true

		# Reuse cached FFmpeg and HarfBuzz from parent/sibling folders if available
		if [ ! -f ffmpeg_ps4/install/lib/libavcodec.a ]; then
			for cache_dir in "../ffmpeg_ps4/install" ../Stremio-PS4-*/ffmpeg_ps4/install "$HOME"/Stremio-PS4-*/ffmpeg_ps4/install; do
				if [ -f "$cache_dir/lib/libavcodec.a" ]; then
					echo "Reusing cached FFmpeg from $cache_dir"
					mkdir -p ffmpeg_ps4
					cp -r "$cache_dir" ffmpeg_ps4/install
					break
				fi
			done
		fi
		if [ ! -f harfbuzz_ps4/install/lib/libharfbuzz.a ]; then
			for cache_dir in "../harfbuzz_ps4/install" ../Stremio-PS4-*/harfbuzz_ps4/install "$HOME"/Stremio-PS4-*/harfbuzz_ps4/install; do
				if [ -f "$cache_dir/lib/libharfbuzz.a" ]; then
					echo "Reusing cached HarfBuzz from $cache_dir"
					mkdir -p harfbuzz_ps4
					cp -r "$cache_dir" harfbuzz_ps4/install
					break
				fi
			done
		fi

		if [ ! -f ffmpeg_ps4/install/lib/libavcodec.a ]; then
			bash tools/build_ffmpeg_ps4.sh
		fi
		if [ ! -f harfbuzz_ps4/install/lib/libharfbuzz.a ]; then
			bash tools/build_harfbuzz_ps4.sh
		fi
		if command -v make >/dev/null 2>&1; then
			# VERSION is a compiler definition as well as an SFO value. Rebuild
			# every object so a previously packaged APP_VERSION cannot survive a bump.
			make -B -f Makefile.ps4 -j"$(nproc)"
		else
			echo "GNU make not found; running built-in parallel PS4 builder..."
			python3 - << 'PYEOF'
import os, glob, subprocess, concurrent.futures, shutil

ver = open("VERSION").read().strip()
parts = ([int(x) for x in ver.split(".")] + [0, 0])[:3]
sfo_major = parts[0] + (1 if parts[0] > 1 or (parts[0] == 1 and parts[1] >= 6) else 0)
pkg_ver = f"{sfo_major:02d}.{parts[1] * 10 + parts[2]:02d}"
tc = os.environ["OO_PS4_TOOLCHAIN"]
bin_dir = os.path.join(tc, "bin", "linux")
out_dir = "build_ps4"
stage_dir = os.path.join(out_dir, "pkg")
os.makedirs(stage_dir, exist_ok=True)

srcs = [
    "src/main.cpp", "src/platform/platform_ps4.cpp", "src/render/renderer.cpp", "src/render/font.cpp", "src/render/bidi.cpp",
    "src/core/charset.cpp", "src/core/commons_wallpapers.cpp", "src/core/content_filter.cpp", "src/core/i18n.cpp", "src/core/introdb.cpp", "src/core/json.cpp", "src/core/models.cpp", "src/core/profiles.cpp", "src/core/stremio.cpp", "src/core/subtitles.cpp", "src/core/updater.cpp",
    "src/net/http.cpp", "src/net/http_ps4.cpp", "src/net/images.cpp", "src/net/range_reader.cpp", "src/net/byte_source.cpp", "src/net/urls.cpp",
    "src/torrent/bencode.cpp", "src/torrent/dht.cpp", "src/torrent/magnet.cpp", "src/torrent/net.cpp", "src/torrent/sha1.cpp",
    "src/torrent/torrent_stream.cpp", "src/torrent/trackers.cpp",
    "src/youtube/youtube.cpp", "src/youtube/youtube_client.cpp", "src/youtube/youtube_related.cpp",
    "src/ui/home_screen.cpp", "src/ui/discover_screen.cpp", "src/ui/addons_screen.cpp", "src/ui/login_screen.cpp", "src/ui/details_screen.cpp", "src/ui/player_screen.cpp",
    "src/ui/card.cpp", "src/ui/components.cpp", "src/ui/tab_bar.cpp", "src/ui/theme.cpp", "src/ui/search_screen.cpp", "src/ui/youtube_screen.cpp", "src/ui/library_screen.cpp", "src/ui/settings_screen.cpp", "src/ui/screensaver.cpp",
    "src/video/video_avplayer.cpp", "src/video/video_ffmpeg.cpp", "src/video/video_player.cpp"
]

cxxflags = [
    "clang++", "--target=x86_64-pc-freebsd12-elf", "-std=gnu++17", "-fPIC", "-funwind-tables", "-O2", "-DSTREMIO_PS4",
    "-isysroot", tc, "-isystem", f"{tc}/include", "-isystem", f"{tc}/include/c++/v1",
    "-Ithird_party/stb", "-Iffmpeg_ps4/install/include", "-Iharfbuzz_ps4/install/include/harfbuzz",
    f'-DAPP_VERSION="{ver}"', "-Wall", "-Wno-unused-function"
]

objs = []
def compile_one(src):
    obj = os.path.join(out_dir, "obj", src[4:-4] + ".o")
    os.makedirs(os.path.dirname(obj), exist_ok=True)
    cmd = cxxflags + ["-c", "-o", obj, src]
    print(" ".join(cmd), flush=True)
    subprocess.run(cmd, check=True)
    return obj

with concurrent.futures.ThreadPoolExecutor(max_workers=os.cpu_count() or 4) as ex:
    objs = list(ex.map(compile_one, srcs))

elf = os.path.join(out_dir, "stremio_ps4.elf")
ldflags = [
    "ld.lld", *objs, "-o", elf, "-m", "elf_x86_64", "-pie", "--script", f"{tc}/link.x", "--eh-frame-hdr",
    f"-L{tc}/lib", "-Lffmpeg_ps4/install/lib", "-lavformat", "-lavcodec", "-lswscale", "-lswresample", "-lavutil",
    "-Lharfbuzz_ps4/install/lib", "-lharfbuzz", "-lc", "-lm", "-lclang_rt.builtins-x86_64", "-lkernel", "-lc++",
    "-lSceSysmodule", "-lSceSystemService", "-lSceUserService", "-lScePad", "-lSceCommonDialog", "-lSceImeDialog", "-lSceFreeType",
    "-lSceNet", "-lSceSsl", "-lSceHttp", "-lSceAvPlayer", "-lSceAudioOut", "-lSceVideoOut", "-lSceGnmDriver",
    "-lScePigletv2VSH", "-lScePrecompiledShaders", "-lSceShellCoreUtil", "-lSceRtc", f"{tc}/lib/crt1.o"
]
print(" ".join(ldflags), flush=True)
subprocess.run(ldflags, check=True)

auth = "000000000000000000000000001C004000FF0000000000800000000000000000000000000000000000000008000400040000000000000008000000000000000080040FFFF000000F000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000000"
subprocess.run([f"{bin_dir}/create-fself", f"-in={elf}", f"-out={out_dir}/stremio_ps4.oelf", "--eboot", f"{stage_dir}/eboot.bin", "--paid", "0x3800000000000035", "--authinfo", auth], check=True)

os.makedirs(f"{stage_dir}/sce_sys/about", exist_ok=True)
os.makedirs(f"{stage_dir}/sce_module", exist_ok=True)
shutil.copy2(f"{tc}/src/modules/libc.prx", f"{stage_dir}/sce_module/")
shutil.copy2(f"{tc}/src/modules/libSceFios2.prx", f"{stage_dir}/sce_module/")
shutil.copy2(f"{tc}/src/modules/right.sprx", f"{stage_dir}/sce_sys/about/")
shutil.copy2("sce_sys/icon0.png", f"{stage_dir}/sce_sys/")
if os.path.exists(f"{stage_dir}/assets"):
    shutil.rmtree(f"{stage_dir}/assets")
os.makedirs(f"{stage_dir}/assets", exist_ok=True)
shutil.copytree("assets/fonts", f"{stage_dir}/assets/fonts")
os.makedirs(f"{stage_dir}/assets/misc", exist_ok=True)
shutil.copy2("LICENSE", f"{stage_dir}/assets/misc/GPL-3.0.txt")
shutil.copy2("src/youtube/NOTICE", f"{stage_dir}/assets/misc/YouTube-NOTICE.txt")
shutil.copy2("third_party/ffmpeg/NOTICE", f"{stage_dir}/assets/misc/FFmpeg-NOTICE.txt")
shutil.copy2("third_party/ffmpeg/COPYING.LGPLv2.1", f"{stage_dir}/assets/misc/LGPL-2.1.txt")
shutil.copy2("third_party/harfbuzz/COPYING", f"{stage_dir}/assets/misc/HarfBuzz-LICENSE.txt")
shutil.copy2("third_party/stremio-core/LICENSE.md", f"{stage_dir}/assets/misc/Stremio-core-LICENSE.txt")
shutil.copy2("third_party/openorbis/NOTICE", f"{stage_dir}/assets/misc/OpenOrbis-NOTICE.txt")
shutil.copy2("third_party/openorbis/musl-COPYRIGHT", f"{stage_dir}/assets/misc/musl-COPYRIGHT.txt")
for name in ["libcxx-LICENSE.txt", "libcxxabi-LICENSE.txt", "libunwind-LICENSE.txt", "compiler-rt-LICENSE.txt"]:
    shutil.copy2(f"third_party/openorbis/{name}", f"{stage_dir}/assets/misc/{name}")

sfo = f"{stage_dir}/sce_sys/param.sfo"
if os.path.exists(sfo):
    os.remove(sfo)
pkgtool = f"{bin_dir}/PkgTool.Core"
cid = "IV0000-STRM00010_00-STREMIOTV0000000"
subprocess.run([pkgtool, "sfo_new", sfo], check=True)
sfo_entries = [
    ("APP_TYPE", "Integer", "4", "1"),
    ("APP_VER", "Utf8", "8", pkg_ver),
    ("ATTRIBUTE", "Integer", "18", "0"),
    ("CATEGORY", "Utf8", "4", "gde"),
    ("FORMAT", "Utf8", "4", "obs"),
    ("CONTENT_ID", "Utf8", "48", cid),
    ("DOWNLOAD_DATA_SIZE", "Integer", "4", "0"),
    ("SYSTEM_VER", "Integer", "4", "84213760"),
    ("TITLE", "Utf8", "128", "Stremio PS4"),
    ("TITLE_ID", "Utf8", "12", "STRM00010"),
    ("VERSION", "Utf8", "8", pkg_ver),
]
for k, t, m, v in sfo_entries:
    subprocess.run([pkgtool, "sfo_setentry", sfo, k, "--type", t, "--maxsize", m, "--value", v], check=True)

assets = []
for r, _, fs in os.walk("assets/fonts"):
    for f in fs:
        assets.append(os.path.join(r, f))
staged = ["eboot.bin", "sce_sys/param.sfo", "sce_sys/icon0.png", "sce_sys/about/right.sprx", "sce_module/libc.prx", "sce_module/libSceFios2.prx", "assets/misc/GPL-3.0.txt", "assets/misc/YouTube-NOTICE.txt", "assets/misc/FFmpeg-NOTICE.txt", "assets/misc/LGPL-2.1.txt", "assets/misc/HarfBuzz-LICENSE.txt", "assets/misc/Stremio-core-LICENSE.txt", "assets/misc/OpenOrbis-NOTICE.txt", "assets/misc/musl-COPYRIGHT.txt", "assets/misc/libcxx-LICENSE.txt", "assets/misc/libcxxabi-LICENSE.txt", "assets/misc/libunwind-LICENSE.txt", "assets/misc/compiler-rt-LICENSE.txt"] + assets
subprocess.run([f"{bin_dir}/create-gp4", "-out", "pkg.gp4", f"--content-id={cid}", "--files", " ".join(staged)], cwd=stage_dir, check=True)
subprocess.run([pkgtool, "pkg_build", "pkg.gp4", ".."], cwd=stage_dir, check=True)
shutil.copy2(f"{out_dir}/{cid}.pkg", f"{out_dir}/Stremio PS4 {ver}.pkg")
shutil.copy2(f"{out_dir}/{cid}.pkg", f"{out_dir}/stremio-ps4-{ver}.pkg")
PYEOF
		fi
		ver=$(cat VERSION | tr -d '[:space:]')
		echo "Package: build_ps4/Stremio PS4 ${ver}.pkg"
		if [ -d "$HOME/Documents" ]; then
			cp -f "build_ps4/Stremio PS4 ${ver}.pkg" "$HOME/Documents/Stremio PS4 ${ver}.pkg"
			echo "✅ Installed to: $HOME/Documents/Stremio PS4 ${ver}.pkg"
		fi
	else
		engine=$(command -v docker || command -v podman || true)
		if [ -z "$engine" ]; then
			echo "Docker/Podman not found; falling back to local toolchain build (--local)..."
			exec "$0" ps4 --local
		fi
		"$engine" build -t stremio-ps4-build tools/docker
		"$engine" run --rm --user "$(id -u):$(id -g)" -v "$PWD":/src stremio-ps4-build ./build.sh ps4 --local
	fi
	;;
desktop)
	dev=OFF
	[ "$mode" = "--dev" ] && dev=ON
	cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DSTREMIO_DEV="$dev"
	cmake --build build -j"$(nproc)"
	echo "Run: build/stremio_ps4"
	;;
test)
	cmake -S . -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
	cmake --build build -j"$(nproc)" --target stremio_ps4_tests
	ctest --test-dir build --output-on-failure
	;;
clean)
	rm -rf build build_ps4
	;;
*)
	echo "usage: $0 ps4 [--local] | desktop [--dev] | test | clean" >&2
	exit 1
	;;
esac
