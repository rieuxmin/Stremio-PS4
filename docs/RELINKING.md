# Relinking the PS4 release

The source-and-compliance archive accompanying the 1.7.1 release includes
the application source, the FFmpeg and HarfBuzz source archives, notices,
the original application objects, and the original HarfBuzz static library.
It also contains source archives for the OpenOrbis SDK and its static runtime.
These materials allow the application to be relinked against a modified
FFmpeg without replacing the original package.

Use the Linux tools and the OpenOrbis toolchain described in BUILDING.md.
The release was built with OpenOrbis v0.5.4. Set `OO_PS4_TOOLCHAIN` to
the extracted `PS4Toolchain` directory. The supplied FFmpeg and HarfBuzz
archives have the SHA-256 values pinned in their respective build scripts.

From the extracted archive's `Stremio-PS4-1.7.1` directory:

```sh
mkdir -p ffmpeg_ps4/src
tar -xJf compliance/ffmpeg-7.1.tar.xz -C ffmpeg_ps4/src
# Make desired modifications in ffmpeg_ps4/src/ffmpeg-7.1.
bash tools/build_ffmpeg_ps4.sh

mkdir -p relinked harfbuzz_ps4/install/lib
cp -R compliance/obj relinked/obj
cp compliance/libharfbuzz.a harfbuzz_ps4/install/lib/
find relinked/obj -name '*.o' -exec touch {} +
make -f Makefile.ps4 OUT="$PWD/relinked" "$PWD/relinked/stremio_ps4.elf"
```

The saved objects target FFmpeg 7.1's ABI. If your library changes its ABI,
recompile the application against its modified headers rather than using
those objects. To create a separate installable package, run
`make -f Makefile.ps4 OUT="$PWD/relinked"` after the relink; this uses the
same packaging tools and dependencies as the normal PS4 build. The output
is written under `relinked/`, not over the release package.

The build script configures FFmpeg and changes the generated `config.h`
setting `HAVE_SYSCTL` from 1 to 0; it does not patch upstream source files.
The compliance directory contains the generated FFmpeg configuration with
machine-specific build paths replaced by placeholders, together with the
original configuration hashes. It also lists the toolchain and source
versions used. The runtime relink itself does not depend on those original
paths.
