#!/bin/sh
# Checks, tests and builds everything. The same command on every system (Git Bash on Windows).
set -eu
cd "$(dirname "$0")/.."
wgpu="$PWD/visual/wgpu"
case "$(uname -s)" in
Darwin) [ -f "$wgpu/libwgpu_native.a" ] ;;
Linux) [ -f "$wgpu/libwgpu_native.so" ] && export LD_LIBRARY_PATH="$wgpu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ;;
# PATH has it too, for the test that Earshine does not look there.
*) [ -f "$wgpu/wgpu_native.dll" ] && export PATH="$wgpu:$PATH" ES_WGPU="$(cygpath -w "$wgpu/wgpu_native.dll")" ;;
esac || { echo "The graphics library is missing. Run tools/build_wgpu.sh once." >&2; exit 1; }
blood check
# Listening to whole songs takes a test several seconds, and far longer while the computer is busy with other things.
BLOOD_TEST_TIMEOUT_MS="${BLOOD_TEST_TIMEOUT_MS:-120000}" blood test
cd app # Blood does not build at a workspace root
case "$(uname -s)" in MINGW* | MSYS*) out=earshine.exe ;; *) out=earshine ;; esac
blood build -o "$out"
