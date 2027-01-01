#!/bin/sh
# Fetches what building needs and git does not have, for GitHub's computers and for anybody else:
#     sh release/get.sh blood FOLDER      the language, for this system; its programs are then in FOLDER, on Windows in FOLDER/bin
#     sh release/get.sh inno FOLDER       Inno Setup, for the Windows installer
#     sh release/get.sh sources FOLDER    the sources that go beside the Linux download
#     sh release/get.sh apple FOLDER      Apple's two public certificates between theirs and ours
# Each file is known by its SHA-256, and has its name only once that is right.
set -eu
what="$1" into="$2"
mkdir -p "$into"
into="$(cd "$into" && pwd)"
blood=0.0.28 inno=7.1.1

fetch() { # ADDRESS SHA-256 NAME
    curl -fsSL --retry 3 --proto '=https' -o "$into/$3.part" "$1"
    if command -v sha256sum >/dev/null; then is="$(sha256sum <"$into/$3.part")"; else is="$(shasum -a 256 <"$into/$3.part")"; fi
    [ "${is%% *}" = "$2" ] || { echo "get: $3 is not the file we know." >&2; exit 1; }
    mv "$into/$3.part" "$into/$3"
}

case "$what $(uname -s) $(uname -m)" in
"blood Darwin arm64") name=macos-arm64.tar.gz sum=67037f4b13d6e8eacfd9f320dac2a02f9f6fe393263bed06d02ba281db2d9ee1 ;;
"blood Linux x86_64") name=linux-x86_64.tar.gz sum=6722f48ec0407017595c0539682077132385607710f1657e3766884a6483365b ;;
"blood M"*" x86_64") name=windows-x86_64.zip sum=096ab95093b94792736121437f43f5eed7a240d14030196c126db79dd1f6aa0b ;;
blood*) echo "get: Blood is not there for this system." >&2; exit 1 ;;
esac

case "$what" in
blood)
    fetch "https://github.com/anomalyco/blood/releases/download/v$blood/blood-$blood-$name" "$sum" "$name"
    case "$name" in *.zip) python -I -m zipfile -e "$into/$name" "$into" ;; *) tar xzf "$into/$name" -C "$into" ;; esac ;;
inno)
    fetch "https://github.com/jrsoftware/issrc/releases/download/is-$(echo $inno | tr . _)/innosetup-$inno-x64.exe" \
        8a5a6711c3766a6e5fb74f280ba0e3551e719ce94538d901fdbd1f8f9920b3f0 setup.exe
    MSYS2_ARG_CONV_EXCL='*' "$into/setup.exe" /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /PORTABLE=1 /CURRENTUSER "/DIR=$(cygpath -w "$into")" ;;
sources)
    ffmpeg="$(sed -n 's/^version=//p' "$(dirname "$0")/ffmpeg.sh")"
    fetch "https://ffmpeg.org/releases/ffmpeg-$ffmpeg.tar.xz" "$(sed -n 's/^sum=\([0-9a-f]*\).*/\1/p' "$(dirname "$0")/ffmpeg.sh")" "ffmpeg-$ffmpeg.tar.xz"
    fetch https://github.com/libfuse/libfuse/releases/download/fuse-3.15.0/fuse-3.15.0.tar.xz \
        70589cfd5e1cff7ccd6ac91c86c01be340b227285c5e200baa284e401eea2ca0 fuse-3.15.0.tar.xz
    fetch https://raw.githubusercontent.com/AppImage/type2-runtime/20251108/patches/libfuse/mount.c.diff \
        1c7fd9e26717545a476b226b083a9f9d05676c180edbd71a04bbd8a73599dc44 fuse-3.15.0-mount.c.diff ;;
apple)
    fetch https://www.apple.com/certificateauthority/DeveloperIDCA.cer 7afc9d01a62f03a2de9637936d4afe68090d2de18d03f29c88cfb0b1ba63587f DeveloperIDCA.cer
    fetch https://www.apple.com/certificateauthority/DeveloperIDG2CA.cer f16cd3c54c7f83cea4bf1a3e6a0819c8aaa8e4a1528fd144715f350643d2df3a DeveloperIDG2CA.cer ;;
*) echo "get: blood, inno, sources or apple?" >&2; exit 1 ;;
esac
