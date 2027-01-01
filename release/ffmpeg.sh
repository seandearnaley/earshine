#!/bin/sh
# Builds the FFmpeg of the Linux package into release/out/ffmpeg: only what opens MP3, M4A, FLAC and WAV, from disk.
# It is under the LGPL: as libraries of its own, unchanged, with its source beside the download.
set -eu
cd "$(dirname "$0")"
version=8.1.4
sum=8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac # its signature was checked on 2027-01-01
mkdir -p out/src
tar="$PWD/out/src/ffmpeg-$version.tar.xz"
[ -f "$tar" ] || curl -fsSL -o "$tar" "https://ffmpeg.org/releases/ffmpeg-$version.tar.xz"
echo "$sum  $tar" | sha256sum -c --quiet
made="$PWD/out/ffmpeg"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
tar xf "$tar" -C "$work"
cd "$work/ffmpeg-$version"
# The libraries keep this line in them, so no folder of ours is in it.
set -- --prefix=/usr --cc=clang --disable-debug --disable-autodetect --disable-everything --disable-programs --disable-doc \
    --disable-network --disable-avdevice --disable-avfilter --disable-swscale --disable-static --enable-shared --enable-protocol=file \
    --enable-demuxer=mp3,mov,aac,flac,wav --enable-parser=mpegaudio,aac,flac \
    --enable-decoder=mp3float,aac,alac,flac,pcm_u8,pcm_s16le,pcm_s24le,pcm_s32le,pcm_f32le,pcm_f64le,pcm_alaw,pcm_mulaw,adpcm_ms,adpcm_ima_wav
./configure "$@" >configure.out || { tail -30 configure.out >&2; exit 1; }
grep '^License' configure.out
make -j"$(nproc)" >make.out 2>&1 || { tail -30 make.out >&2; exit 1; }
rm -rf "$made"
make install DESTDIR="$made" >/dev/null 2>&1
strip --strip-unneeded "$made"/usr/lib/lib*.so.*
cp COPYING.LGPLv2.1 "$made/"
printf 'FFmpeg %s from https://ffmpeg.org/releases/ffmpeg-%s.tar.xz\nSHA-256 %s\n./configure %s\n' "$version" "$version" "$sum" "$*" >"$made/BUILT.txt"
ls -lL "$made"/usr/lib/lib*.so | awk '{ print $5, $NF }'
