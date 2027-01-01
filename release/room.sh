#!/bin/sh
# Runs a command in the room the Linux package is built in, for example: sh release/room.sh sh release/linux.sh
# It needs Docker, and takes Blood and Rust from this computer, which has to be Linux on x86-64.
set -eu
cd "$(dirname "$0")/.."
blood="$(dirname "$(readlink -f "$(command -v blood)")")"
rust="$(rustc --print sysroot)"
docker build -q -t earshine-build -f release/Containerfile release >/dev/null
exec docker run --rm -v "$PWD:/work" -v "$blood:/given/blood" -v "$rust:/given/rust:ro" -w /work \
    -e HOME=/tmp/home -e CARGO_HOME=/tmp/cargo -e BLOOD_NO_VERDICT_CACHE -e BLOOD_TEST_TIMEOUT_MS \
    -e PATH=/given/blood:/given/rust/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin \
    earshine-build sh -c 'mkdir -p "$HOME" && exec "$@"' room "$@"
