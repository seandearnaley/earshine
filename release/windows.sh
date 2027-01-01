#!/bin/sh
# Packs the Windows installer and a ZIP into release/out, from the program that tools/check.sh has built and tested. In Git Bash.
# ES_ISCC is Inno Setup's ISCC.exe. ES_SIGN is a command that signs the file named after it; without it nothing is signed.
set -eu
cd "$(dirname "$0")/.."
out="$PWD/release/out"
version="$(sed -n 's/^ *version: "\(.*\)".*$/\1/p' app/package.blood)"
dir="$out/Earshine-$version-windows-x64"
rm -rf "$dir" && mkdir -p "$dir"
cp app/earshine.exe visual/wgpu/wgpu_native.dll LICENSE NOTICES.txt "$dir/"
cp -R look/fonts visuals "$dir/"
cp art/icons/256.png "$dir/earshine.png" # for About
# Windows does not bring this one, and Microsoft offers it for laying it beside a program.
studio="$("/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe" -latest -products '*' -property installationPath)"
cp "$(ls "$(cygpath "$studio")"/VC/Redist/MSVC/*/x64/Microsoft.VC*.CRT/vcruntime140.dll | sort -V | tail -1)" "$dir/"
icon=art/icons/Earshine.ico
[ -f "$icon" ] || { icon=; echo "without an icon"; }
python -I release/finish_exe.py "$dir/earshine.exe" "$version" $icon
if [ -n "${ES_SIGN:-}" ]; then $ES_SIGN "$dir/earshine.exe"; $ES_SIGN "$dir/wgpu_native.dll"; fi
python -I release/look_inside_tests.py
python -I release/look_inside.py "$dir"

rm -f "$dir.zip"
(cd "$out" && python -I -m zipfile -c "$dir.zip" "$(basename "$dir")/")
MSYS2_ARG_CONV_EXCL='*' "${ES_ISCC:-$out/inno/ISCC.exe}" /Qp "/DVersion=$version" "/DFrom=$(cygpath -w "$dir")" "/DOut=$(cygpath -w "$out")" \
    ${icon:+"/DIcon=$(cygpath -w "$PWD/$icon")"} "$(cygpath -w release/earshine.iss)"
if [ -n "${ES_SIGN:-}" ]; then $ES_SIGN "$dir-setup.exe"; fi
python -I release/look_inside.py "$dir.zip" "$dir-setup.exe"
ls -l "$dir.zip" "$dir-setup.exe"
