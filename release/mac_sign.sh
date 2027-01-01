#!/bin/sh
# For GitHub's Mac only: signs the program in app/earshine, packs it, has Apple check it, and attaches Apple's answer.
# It starts nothing of what it signs, since that was built by others' scripts. The certificate lives in a keychain of its own, which is gone at the end. On the owner's Mac see docs/release.md instead.
set -eu
cd "$(dirname "$0")/.."
missing=
for name in MAC_CERTIFICATE MAC_CERTIFICATE_PASSWORD APPLE_ID APPLE_APP_PASSWORD APPLE_TEAM_ID; do
    eval "[ -n \"\${$name:-}\" ]" || missing="$missing $name"
done
[ -z "$missing" ] || { echo "Not there yet in GitHub's environment \"release\":$missing. docs/release.md says how." >&2; exit 1; }
# From here on no program that is started finds them in its environment.
certificate="$MAC_CERTIFICATE" opens="$MAC_CERTIFICATE_PASSWORD" person="$APPLE_ID" login="$APPLE_APP_PASSWORD" team="$APPLE_TEAM_ID"
unset MAC_CERTIFICATE MAC_CERTIFICATE_PASSWORD APPLE_ID APPLE_APP_PASSWORD APPLE_TEAM_ID
export ES_LOOK_ONLY=1

box="$(mktemp -d)"
chain="$box/release.keychain-db"
trap 'security delete-keychain "$chain" 2>/dev/null || true; rm -rf "${box:?}"' EXIT
lock="$(openssl rand -hex 24)"
security create-keychain -p "$lock" "$chain"
security set-keychain-settings -lut 3600 "$chain"
security unlock-keychain -p "$lock" "$chain"
sh release/get.sh apple "$box/apple"
for one in "$box"/apple/*.cer; do security import "$one" -k "$chain" >/dev/null; done
printf %s "$certificate" | base64 --decode >"$box/ours.p12"
security import "$box/ours.p12" -k "$chain" -P "$opens" -T /usr/bin/codesign >/dev/null
security set-key-partition-list -S apple-tool:,apple: -s -k "$lock" "$chain" >/dev/null
security list-keychains -d user -s "$chain" login.keychain-db
ES_SIGN="$(security find-identity -v -p codesigning "$chain" | awk '/Developer ID Application/ { print $2; exit }')"
[ -n "$ES_SIGN" ] || { echo "The certificate is not a valid \"Developer ID Application\", or it has run out." >&2; exit 1; }
export ES_SIGN
sh release/mac.sh

dmg="$(ls release/out/Earshine-*-mac-arm64.dmg)"
told="$box/told.json"
xcrun notarytool submit --apple-id "$person" --password "$login" --team-id "$team" --wait --timeout 30m --output-format json "$dmg" >"$told"
status="$(plutil -extract status raw "$told")"
echo "Apple says: $status"
if [ "$status" != Accepted ]; then
    xcrun notarytool log --apple-id "$person" --password "$login" --team-id "$team" "$(plutil -extract id raw "$told")" >&2
    exit 1
fi
xcrun stapler staple "$dmg"
spctl -a -t open --context context:primary-signature -vv "$dmg"
spctl -a -vv release/out/Earshine.app
python3 -I release/look_inside.py "$dmg"
