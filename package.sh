#!/bin/sh
# Builds slim, game-directory-only release archives in releases/.
# Pass --with-64 (or HFR64=1) to also build releases/touhou_hfr64_th06nc_v<Version>.zip
# for the experimental x64 New Classic runtime.
set -eu
V='0.14-test'
WITH64="${HFR64:-0}"
for arg in "$@"; do
    case "$arg" in
        --with-64) WITH64=1 ;;
        -*) echo "Unknown option: $arg" >&2; exit 1 ;;
        *) V="$arg" ;;
    esac
done
case "$V" in *[!A-Za-z0-9.-]*|'') echo 'Invalid version' >&2; exit 1;; esac
cd "$(dirname "$0")"
ROOT=$(pwd)
./build.sh
if [ "$WITH64" = 1 ]; then ./build64.sh; fi
P=$(mktemp -d build/package.XXXXXX)
trap 'rm -rf "$P"' EXIT INT TERM
R32="$P/x86"
mkdir -p "$R32/shaders" releases

CN_INI="touhou_hfr_cn.ini"
if [ -f "build/touhou_hfr_cn.ini" ]; then CN_INI="build/touhou_hfr_cn.ini"; fi

# 32-bit game-directory deployment archive (TH07, TH08, TH10-TH16, TH18, TH20):
# extract directly into the game directory beside thXX.exe.
cp build/dinput8.dll build/touhou_hfr.dll build/touhou_hfr.exe build/touhou_hfr_cn.exe build/touhou_hfr.ini "$CN_INI" "$R32/"
cp shaders/*.hlsl shaders/README.md "$R32/shaders/"
# d3d8to9 is linked into the 32-bit runtime; BSD-2-Clause wants its licence with the binary.
cp third_party/d3d8to9/LICENSE.md "$R32/D3D8TO9_LICENSE.md"

rm -f "releases/touhou_hfr_v$V.zip"
(cd "$R32" && zip -qr "$ROOT/releases/touhou_hfr_v$V.zip" .)
echo "releases/touhou_hfr_v$V.zip"

if [ "$WITH64" = 1 ]; then
    # 64-bit game-directory deployment archive (TH06 New Classic only):
    # extract directly into the game directory beside th06nc.exe (no 32-bit DLLs).
    R64="$P/x64"
    mkdir -p "$R64"
    cp build/dxgi.dll build/touhou_hfr64.dll build/touhou_hfr64.exe build/touhou_hfr_cn.exe build/touhou_hfr.ini "$CN_INI" "$R64/"
    rm -f "releases/touhou_hfr64_th06nc_v$V.zip"
    (cd "$R64" && zip -qr "$ROOT/releases/touhou_hfr64_th06nc_v$V.zip" .)
    echo "releases/touhou_hfr64_th06nc_v$V.zip"
fi
