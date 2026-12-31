#!/bin/sh
# Checks, tests and builds everything. The same command on every system (Git Bash on Windows).
set -eu
cd "$(dirname "$0")/.."
wgpu="$PWD/visual/wgpu"
case "$(uname -s)" in
Darwin) [ -f "$wgpu/libwgpu_native.a" ] ;;
Linux) [ -f "$wgpu/libwgpu_native.so" ] && export LD_LIBRARY_PATH="$wgpu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ;;
*) [ -f "$wgpu/wgpu_native.dll" ] && export PATH="$wgpu:$PATH" ;;
esac || { echo "The graphics library is missing. Run tools/build_wgpu.sh once." >&2; exit 1; }
blood check
blood test
cd app # Blood does not build at a workspace root
case "$(uname -s)" in MINGW* | MSYS*) out=earshine.exe ;; *) out=earshine ;; esac
blood build -o "$out"
