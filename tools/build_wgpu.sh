#!/bin/sh
# Builds the graphics library the visuals draw with, into visual/wgpu/ (not in git). Once per computer, about 2 minutes.
# Ours and not the ready-made one: it asks for memory in small blocks, it does not end the program when the graphics chip is
# gone, and it brings only the graphics system we use.
# On Windows run it in Git Bash. It downloads the source (3 MB) and the Rust parts named in its lock file (about 40 MB).
set -eu
cd "$(dirname "$0")/.."
tag=v29.0.1.1
commit=6aed50955d934ac36049ba8d002034841633ae02 # also pins the headers, a submodule
into="$PWD/visual/wgpu"
tools="$PWD/tools"

missing() { echo "build_wgpu: $1" >&2; exit 1; }
command -v git >/dev/null || missing "Git is missing."
command -v cargo >/dev/null || missing "Rust is missing: https://rustup.rs"
case "$(uname -s)" in
Darwin) with=metal lib=libwgpu_native.a clang="$(xcode-select -p 2>/dev/null)" ;;
# Blood's window needs the same library there, and OpenGL where there is no Vulkan. So one shared file does for both.
Linux) with=vulkan,gles lib=libwgpu_native.so clang="${LIBCLANG_PATH:-$(command -v clang || true)}" ;;
MINGW* | MSYS*)
    with=vulkan lib=wgpu_native.dll
    export LIBCLANG_PATH="${LIBCLANG_PATH:-C:\\Program Files\\LLVM\\bin}"
    clang="$(ls "$LIBCLANG_PATH/libclang.dll" 2>/dev/null || true)" ;;
*) missing "this system is not known." ;;
esac
[ -n "$clang" ] || missing "Clang is missing. Its folder with libclang goes into LIBCLANG_PATH."
# The source names an older Rust. Without this, rustup would fetch that one unasked.
if [ -z "${RUSTUP_TOOLCHAIN:-}" ] && command -v rustup >/dev/null; then
    RUSTUP_TOOLCHAIN="$(rustup default | cut -d' ' -f1)"
    export RUSTUP_TOOLCHAIN
fi

mkdir -p "$into"
src="$into/src"
if [ ! -d "$src/.git" ]; then
    git -c core.autocrlf=false clone -q --depth 1 --branch "$tag" https://github.com/gfx-rs/wgpu-native "$src"
fi
[ "$(git -C "$src" rev-parse HEAD)" = "$commit" ] || missing "the source is not the one we know ($tag). Look before you go on."
git -C "$src" -c core.autocrlf=false submodule --quiet update --init --depth 1 ffi/webgpu-headers
git -C "$src" checkout -q -- src
git -C "$src" apply "$tools/wgpu-small-memory.patch" "$tools/wgpu-lost-chip.patch"
# The library would name the folders it was built in, and with them who built it.
here() { if command -v cygpath >/dev/null; then cygpath -w "$1"; else printf %s "$1"; fi; }
CARGO_ENCODED_RUSTFLAGS="$(printf '%s\037%s' "--remap-path-prefix=$(here "${CARGO_HOME:-$HOME/.cargo}")=cargo" "--remap-path-prefix=$(here "$src")=wgpu-native")"
export CARGO_ENCODED_RUSTFLAGS
(cd "$src" && cargo build --release --locked --no-default-features --features "wgsl,$with")
cp "$src/target/release/$lib" "$into/"
if [ "$lib" = wgpu_native.dll ]; then
    cp "$src/target/release/wgpu_native.dll.lib" "$into/" # what the linker needs
    cp "$into/$lib" app/                                  # what the program needs beside it
fi
ls -l "$into/$lib"
