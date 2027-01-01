#!/bin/sh
# Packs the Mac app into release/out, from the program that tools/check.sh has built and tested:
#     sh release/mac.sh                         to try it on this Mac only
#     ES_SIGN=... sh release/mac.sh             for others: the name of the certificate to sign with
# For others it still has to be sent to Apple (see docs/release.md).
set -eu
cd "$(dirname "$0")/.."
out="$PWD/release/out"
version="$(sed -n 's/^ *version: "\(.*\)"$/\1/p' app/package.blood)"
# macOS keeps what a person allowed under the id and the signature, so a package for trying has another one.
if [ -n "${ES_SIGN:-}" ]; then sign="$ES_SIGN" id="$(cat release/id.txt)"; else sign=- id=test.earshine; fi

app="$out/Earshine.app"
rm -rf "$app" && mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
sed -e "s/@ID@/$id/" -e "s/@VERSION@/$version/" release/Info.plist >"$app/Contents/Info.plist"
plutil -lint -s "$app/Contents/Info.plist"
strip -S -x -o "$app/Contents/MacOS/Earshine" app/earshine
cp -R look/fonts visuals LICENSE NOTICES.txt "$app/Contents/Resources/"
if [ -f art/icons/Earshine.icns ]; then cp art/icons/Earshine.icns "$app/Contents/Resources/"; else echo "without an icon"; fi
cp art/icons/256.png "$app/Contents/Resources/earshine.png" # for About
xattr -cr "$app"
# The strict rules, and no exception from them.
if [ "$sign" = - ]; then stamp=--timestamp=none; else stamp=--timestamp; fi
codesign --force --options runtime "$stamp" --sign "$sign" "$app"
codesign --verify --strict --deep "$app"
python3 -I release/look_inside_tests.py
python3 -I release/look_inside.py "$app"

dmg="$out/Earshine-$version-mac-arm64.dmg"
box="$(mktemp -d)"
trap 'rm -rf "$box"' EXIT
cp -R "$app" "$box/"
ln -s /Applications "$box/Applications"
rm -f "$dmg"
hdiutil create -quiet -fs APFS -format ULFO -volname Earshine -srcfolder "$box" "$dmg"
[ "$sign" = - ] || codesign "$stamp" --sign "$sign" "$dmg"
python3 -I release/look_inside.py "$dmg"
ls -l "$dmg"
