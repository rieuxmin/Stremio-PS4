#!/bin/bash
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -f "$tmp/tools/bump_version.sh" "$tmp/VERSION"; rmdir "$tmp/tools" "$tmp/assets/fonts" "$tmp/assets" "$tmp"' EXIT
mkdir -p "$tmp/tools" "$tmp/assets/fonts"
cp "$root/tools/bump_version.sh" "$tmp/tools/"

printf '1.6.8\n' > "$tmp/VERSION"
bash "$tmp/tools/bump_version.sh" >/dev/null
test "$(cat "$tmp/VERSION")" = '1.6.9'
bash "$tmp/tools/bump_version.sh" >/dev/null
test "$(cat "$tmp/VERSION")" = '1.7.0'
printf '1.9.9\n' > "$tmp/VERSION"
bash "$tmp/tools/bump_version.sh" >/dev/null
test "$(cat "$tmp/VERSION")" = '2.0.0'
check_pkg_version() {
    printf '%s\n' "$1" > "$tmp/VERSION"
    local actual
    actual=$(cd "$tmp" && printf 'print-pkg:\n\t@echo $(PKG_VERSION)\n' |
        make -s -f "$root/Makefile.ps4" -f - print-pkg)
    test "$actual" = "$2"
}
check_pkg_version 1.5.17 01.67
check_pkg_version 1.6.0 02.60
check_pkg_version 1.6.9 02.69
check_pkg_version 1.7.0 02.70
check_pkg_version 1.9.9 02.99
check_pkg_version 2.0.0 03.00
if bash "$tmp/tools/bump_version.sh" '1.6.10' >/dev/null 2>&1; then
    echo "Multi-digit patch accepted" >&2
    exit 1
fi
test "$(cat "$tmp/VERSION")" = '2.0.0'
