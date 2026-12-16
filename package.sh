#!/bin/bash
# Stremio PS4 - Automated Build, Documents Exporter, Zip Packager & Version Bumper
#
# Usage:
#   ./package.sh          -> Builds current version, installs PKG into ~/Documents, creates ZIP
#   ./package.sh --bump   -> Increments version first (e.g. 1.2.0 -> 1.2.1), builds PKG & creates ZIP
#   ./package.sh 1.2.0    -> Sets specific version, builds PKG & creates ZIP
set -euo pipefail
cd "$(dirname "$0")"

# Ensure all scripts have execute permissions
chmod +x *.sh tools/*.sh 2>/dev/null || true

# 1. Handle Version Bumping if requested
if [ "${1:-}" = "--bump" ]; then
    bash ./tools/bump_version.sh
elif [ -n "${1:-}" ] && [ "${1:-}" != "--local" ]; then
    bash ./tools/bump_version.sh "$1"
fi

VER=$(cat VERSION | tr -d '[:space:]')
PKG_NAME="Stremio PS4 ${VER}.pkg"
echo "=============================================="
echo "  Stremio PS4: Building & Packaging v${VER}"
echo "=============================================="

# Fix any clock skew / future timestamps from extracted archives
touch Makefile.ps4 VERSION src/*/*.cpp src/*/*.h 2>/dev/null || true

# 1b. Apply custom app cover from ~/Downloads/stremio.png if present
for CUSTOM_ICON in "${HOME}/Downloads/stremio.png" "${HOME}/Downloads/Stremio.png" "./stremio.png"; do
    if [ -f "$CUSTOM_ICON" ]; then
        echo "🎨 Applying custom PS4 app cover from: $CUSTOM_ICON"
        mkdir -p sce_sys
        if command -v ffmpeg >/dev/null 2>&1; then
            ffmpeg -y -loglevel error -i "$CUSTOM_ICON" \
                -vf "scale=512:512:force_original_aspect_ratio=increase,crop=512:512" \
                -pix_fmt rgb24 sce_sys/icon0.png
        elif command -v convert >/dev/null 2>&1; then
            convert "$CUSTOM_ICON" -resize 512x512^ -gravity center -extent 512x512 \
                -alpha off -depth 8 -define png:color-type=2 sce_sys/icon0.png
        else
            cp -f "$CUSTOM_ICON" sce_sys/icon0.png
        fi
        break
    fi
done

# 2. Build the PS4 Package
bash ./build.sh ps4 --local

PKG_FILE="build_ps4/${PKG_NAME}"
if [ ! -f "$PKG_FILE" ]; then
    echo "❌ Build failed: $PKG_FILE was not generated." >&2
    exit 1
fi

# 3. Copy PKG to ~/Documents
DOCS_DIR="${HOME}/Documents"
mkdir -p "$DOCS_DIR"
cp -f "$PKG_FILE" "${DOCS_DIR}/${PKG_NAME}"
echo "✅ PKG installed to: ${DOCS_DIR}/${PKG_NAME}"

# 4. Generate clean source ZIP in ~/Downloads and ~/Documents
ZIP_NAME="Stremio-PS4-${VER}.zip"
ZIP_DEST="${DOCS_DIR}/${ZIP_NAME}"

echo "📦 Generating clean source ZIP: ${ZIP_DEST}..."
if command -v zip >/dev/null 2>&1; then
    rm -f "/tmp/${ZIP_NAME}"
    zip -q -r "/tmp/${ZIP_NAME}" . -x "build/*" "build_ps4/*" ".git/*" "ffmpeg_ps4/build/*" "harfbuzz_ps4/build/*" "*.o" "*.pkg"
    mv -f "/tmp/${ZIP_NAME}" "$ZIP_DEST"
else
    python3 -c "
import os, zipfile
ignore_dirs = {'build', 'build_ps4', '.git', '__pycache__', 'install'}
with zipfile.ZipFile('$ZIP_DEST', 'w', zipfile.ZIP_DEFLATED) as zf:
    for root, dirs, files in os.walk('.'):
        dirs[:] = [d for d in dirs if d not in ignore_dirs and not d.endswith('_build')]
        for f in files:
            if f.endswith('.o') or f.endswith('.pkg') or f.endswith('.elf') or f.endswith('.oelf'):
                continue
            full = os.path.join(root, f)
            rel = os.path.relpath(full, '.')
            zf.write(full, rel)
"
fi

# Also place a copy in Downloads if ~/Downloads exists
if [ -d "${HOME}/Downloads" ]; then
    cp -f "$ZIP_DEST" "${HOME}/Downloads/${ZIP_NAME}"
fi

echo "✅ Source ZIP created: ${ZIP_DEST}"
echo "=============================================="
echo "🎉 SUCCESS: v${VER} is ready!"
echo "   - PS4 Package: ${DOCS_DIR}/${PKG_NAME}"
echo "   - Source ZIP:  ${ZIP_DEST}"
echo "=============================================="
