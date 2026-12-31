#!/bin/sh
# Checks, tests and builds everything. The same command on every system (Git Bash on Windows).
set -eu
cd "$(dirname "$0")/.."
blood check
blood test
cd app # Blood does not build at a workspace root
case "$(uname -s)" in MINGW* | MSYS*) out=earshine.exe ;; *) out=earshine ;; esac
blood build -o "$out"
