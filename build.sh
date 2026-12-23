#!/bin/sh
# Build WinImageViewer. Run in MSYS2 UCRT64 (gcc, windres and make on PATH).
#   ./build.sh               build build/WinImageViewer.exe
#   ./build.sh --package     also build the installer in dist/ (needs Inno Setup 6.3+)
#   ./build.sh --tag v1.2.3  also fail if the tag does not match src/version.h
# Set ISCC=/path/to/ISCC.exe if Inno Setup is not found automatically.
set -eu
cd "$(dirname "$0")"

die() { echo "build.sh: $*" >&2; exit 1; }

to_unix() { if command -v cygpath >/dev/null 2>&1; then cygpath -u "$1"; else printf '%s\n' "$1" | tr '\\' /; fi; }
to_win() { if command -v cygpath >/dev/null 2>&1; then cygpath -w "$1"; else printf '%s\n' "$1"; fi; }

iscc_candidates() {
    for v in 7 6; do
        for base in "/c/Program Files" "/c/Program Files (x86)" "C:/Program Files" "C:/Program Files (x86)"; do
            echo "$base/Inno Setup $v/ISCC.exe"
        done
        if [ -n "${LOCALAPPDATA:-}" ]; then echo "$(to_unix "$LOCALAPPDATA")/Programs/Inno Setup $v/ISCC.exe"; fi
    done
}

find_iscc() {
    if [ -n "${ISCC:-}" ]; then echo "$ISCC"; return 0; fi
    for name in ISCC.exe iscc; do
        if command -v "$name" >/dev/null 2>&1; then command -v "$name"; return 0; fi
    done
    old_ifs=$IFS
    IFS='
'
    for c in $(iscc_candidates); do
        if [ -f "$c" ]; then IFS=$old_ifs; echo "$c"; return 0; fi
    done
    IFS=$old_ifs
    return 1
}

version_part() {
    sed -n "s/^#define[[:space:]]\{1,\}WIV_VERSION_$1[[:space:]]\{1,\}\([0-9]\{1,\}\)[[:space:]]*\$/\1/p" src/version.h
}

package=0
tag=""
while [ $# -gt 0 ]; do
    case "$1" in
        --package) package=1; shift ;;
        --tag) [ $# -ge 2 ] || die "--tag needs a value"; tag=$2; shift 2 ;;
        -h|--help) sed -n '2,6s/^# \{0,1\}//p' "$0"; exit 0 ;;
        *) die "unknown option: $1" ;;
    esac
done

major=$(version_part MAJOR)
minor=$(version_part MINOR)
patch=$(version_part PATCH)
[ -n "$major" ] && [ -n "$minor" ] && [ -n "$patch" ] || die "WIV_VERSION_MAJOR/MINOR/PATCH not found in src/version.h"
version="$major.$minor.$patch"
[ -z "$tag" ] || [ "$tag" = "v$version" ] || die "tag $tag does not match src/version.h (v$version)"

for tool in gcc windres make; do
    command -v "$tool" >/dev/null 2>&1 || die "$tool not found. Run this script in MSYS2 UCRT64."
done

make clean
make
exe=build/WinImageViewer.exe
echo "WinImageViewer $version: $exe"

if [ "$package" -eq 1 ]; then
    # The installer is labelled x64, so refuse any other architecture.
    if command -v objdump >/dev/null 2>&1; then
        objdump -f "$exe" | grep -q 'pei-x86-64' || die "$exe is not a Windows x64 executable"
    fi
    iscc=$(find_iscc) || die "Inno Setup 6.3+ not found. Install it or set ISCC=/path/to/ISCC.exe."
    mkdir -p dist
    # ISCC resolves relative paths against the .iss folder, so pass absolute paths.
    # MSYS2_ARG_CONV_EXCL keeps MSYS2 from rewriting the /D... switches as paths.
    root=$(pwd)
    MSYS2_ARG_CONV_EXCL='*' MSYS_NO_PATHCONV=1 \
        "$iscc" "/DAppVersion=$version" "/DSourceDir=$(to_win "$root")" \
        "/DAppExecutable=$(to_win "$root/$exe")" "/DPackageOutput=$(to_win "$root/dist")" \
        "$(to_win "$root/packaging/WinImageViewer.iss")"
    installer="dist/WinImageViewer-$version-windows-x64-setup.exe"
    [ -f "$installer" ] || die "installer not found at $installer"
    echo "WinImageViewer $version: $installer"
fi
