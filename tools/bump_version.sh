#!/bin/bash
# Automatically increments version or sets a specific version:
# Usage:
#   ./tools/bump_version.sh         (increments patch: 1.1.1 -> 1.1.2)
#   ./tools/bump_version.sh 1.2.0   (sets explicit version)
set -euo pipefail
cd "$(dirname "$0")/.."

current=$(cat VERSION | tr -d '[:space:]')
if [ -n "${1:-}" ]; then
    new_ver="$1"
else
    IFS='.' read -r major minor patch <<< "$current"
    if ! [[ "$major" =~ ^[0-9]+$ && "$minor" =~ ^[0-9]+$ && "$patch" =~ ^[0-9]+$ ]] ||
            (( 10#$minor > 9 || 10#$patch > 9 )); then
        echo "Current version must have single-digit minor and patch components; specify a new version." >&2
        exit 1
    fi
    major=$((10#$major))
    minor=$((10#$minor))
    patch=$((10#$patch))
    patch=$((patch + 1))
    if (( patch > 9 )); then
        patch=0
        minor=$((minor + 1))
        if (( minor > 9 )); then
            minor=0
            major=$((major + 1))
        fi
    fi
    new_ver="${major}.${minor}.${patch}"
fi

if ! [[ "$new_ver" =~ ^(0|[1-9][0-9]*)\.[0-9]\.[0-9]$ ]]; then
    echo "Version must be major.minor.patch with single-digit minor and patch components." >&2
    exit 1
fi

echo "$new_ver" > VERSION
echo "Version updated: $current -> $new_ver"
echo "Next build will produce: build_ps4/Stremio PS4 ${new_ver}.pkg"
