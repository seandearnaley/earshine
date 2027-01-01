#!/bin/sh
# Checks, tests and builds everything. The same command on every system (Git Bash on Windows).
# "tools/check.sh build" leaves the tests out, when the same source has passed them.
set -eu
cd "$(dirname "$0")/.."
wgpu="$PWD/visual/wgpu"
case "$(uname -s)" in
Darwin) [ -f "$wgpu/libwgpu_native.a" ] ;;
Linux) [ -f "$wgpu/libwgpu_native.so" ] && export LD_LIBRARY_PATH="$wgpu${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" ;;
# PATH has it too, for the test that Earshine does not look there.
*) [ -f "$wgpu/wgpu_native.dll" ] && export PATH="$wgpu:$PATH" ES_WGPU="$(cygpath -w "$wgpu/wgpu_native.dll")" ;;
esac || { echo "The graphics library is missing. Run tools/build_wgpu.sh once." >&2; exit 1; }
# Blood would build for processors after 2013 only. This is every one since 2009, and no slower here.
case "$(uname -m)" in x86_64) export BLOOD_CPU="${BLOOD_CPU:-x86-64-v2}" ;; esac
blood check
# Listening to whole songs takes a test several seconds, and far longer while the computer is busy with other things.
[ "${1:-}" = build ] || BLOOD_TEST_TIMEOUT_MS="${BLOOD_TEST_TIMEOUT_MS:-120000}" blood test
cd app # Blood does not build at a workspace root
case "$(uname -s)" in MINGW* | MSYS*) out=earshine.exe ;; *) out=earshine ;; esac
blood build -o "$out"
