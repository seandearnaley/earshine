#!/bin/sh
# Builds the Linux package into release/out: an AppImage and the same as a .tar.gz. Run it in the room of release/Containerfile,
# with Blood and Rust in PATH. release/out/src has FFmpeg's source and the start of an AppImage, or they are fetched.
set -eu
cd "$(dirname "$0")/.."
root="$PWD" out="$PWD/release/out"
version="$(sed -n 's/^ *version: "\(.*\)"$/\1/p' app/package.blood)"
[ -d "$out/ffmpeg" ] || sh release/ffmpeg.sh
[ -f visual/wgpu/libwgpu_native.so ] || sh tools/build_wgpu.sh

# Blood takes headers only from its packages and the system's folders. This is the room's own system.
mkdir -p /usr/local/include/webgpu
cp -R "$out/ffmpeg/usr/include/." /usr/local/include/
cp visual/native/webgpu/*.h /usr/local/include/webgpu/
# Blood links what it is told to; the folders and the path to our own libraries come from here.
tools="$(mktemp -d /usr/local/bin/es.XXXX)"
trap 'rm -rf "$tools"' EXIT
cat >"$tools/clang" <<END
#!/bin/sh
# Blood also has programs look in /usr/local/lib, where anything may lie.
for a; do shift; case "\$a" in -Wl,-rpath,/usr/local/lib | -Wl,-rpath=/usr/local/lib) ;; *) set -- "\$@" "\$a" ;; esac; done
exec /usr/bin/clang -DUI_LINUX_HAS_WGPU=1 -ffile-prefix-map=$root=earshine $(pkg-config --cflags libpipewire-0.3 dbus-1 freetype2 harfbuzz fontconfig) \\
    -L$out/ffmpeg/usr/lib -L$root/visual/wgpu -Wl,-rpath-link,$out/ffmpeg/usr/lib -Wl,--disable-new-dtags -Wl,-rpath,'\$ORIGIN' "\$@"
END
chmod +x "$tools/clang"
export BLOOD_CC="$tools/clang" LD_LIBRARY_PATH="$root/visual/wgpu:$out/ffmpeg/usr/lib"
# Blood starts the tests without that variable. So the room knows the two folders until the package is made, which has to do without.
ours=/etc/ld.so.conf.d/earshine.conf
printf '%s\n' "$root/visual/wgpu" "$out/ffmpeg/usr/lib" >"$ours"
ldconfig
sh tools/check.sh ${1:+"$1"} # "build" leaves the tests out
unset LD_LIBRARY_PATH
: >"$ours"
ldconfig

dir="$out/Earshine-$version-linux-x86_64"
rm -rf "$dir" && mkdir -p "$dir/bin" "$dir/lib/earshine" "$dir/share/earshine" "$dir/share/doc/earshine" "$dir/share/applications"
strip --strip-all -o "$dir/lib/earshine/earshine" app/earshine
install -m 755 release/earshine.sh "$dir/bin/earshine"
strip --strip-unneeded -o "$dir/lib/earshine/libwgpu_native.so" visual/wgpu/libwgpu_native.so
for lib in avcodec avformat avutil swresample; do # under the name the program asks for
    cp -L "$(ls "$out/ffmpeg/usr/lib/lib$lib.so".?? 2>/dev/null || ls "$out/ffmpeg/usr/lib/lib$lib.so".?)" "$dir/lib/earshine/"
done
cp -R look/fonts "$dir/share/earshine/fonts"
cp -R visuals "$dir/share/earshine/visuals"
cp LICENSE NOTICES.txt "$dir/share/doc/earshine/"
cp "$out/ffmpeg/BUILT.txt" "$dir/share/doc/earshine/FFmpeg.txt"
cp release/earshine.desktop "$dir/share/applications/"
desktop-file-validate "$dir/share/applications/earshine.desktop"
id="$(cat release/id.txt)" maker="$(sed -n 's/^Copyright (c) [0-9-]* //p' LICENSE)"
mkdir -p "$dir/share/metainfo"
sed "s/@ID@/$id/g; s/@MAKER@/$maker/; s/@VERSION@/$version/; s/@DATE@/$(date -u +%F)/" release/earshine.metainfo.xml >"$dir/share/metainfo/$id.metainfo.xml"
for size in 16 32 48 64 128 256 512; do
    [ -f "art/icons/$size.png" ] || continue
    mkdir -p "$dir/share/icons/hicolor/${size}x$size/apps" && cp "art/icons/$size.png" "$dir/share/icons/hicolor/${size}x$size/apps/earshine.png"
done
python3 -I release/look_inside_tests.py
python3 -I release/look_inside.py "$dir"
tar czf "$dir.tar.gz" --owner=0 --group=0 -C "$out" "$(basename "$dir")"

# The same in one file that starts by itself: a small program of the AppImage project, and the folder packed behind it.
start="$out/src/runtime-x86_64"
[ -f "$start" ] || curl -fsSL -o "$start" https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
echo "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d  $start" | sha256sum -c --quiet
app="$(mktemp -d)"
cp -R "$dir" "$app/usr"
ln -s usr/bin/earshine "$app/AppRun"
ln -s usr/share/applications/earshine.desktop "$app/earshine.desktop"
[ -f art/icons/256.png ] && cp art/icons/256.png "$app/earshine.png" && ln -s earshine.png "$app/.DirIcon"
chmod 755 "$app"
mksquashfs "$app" "$app.img" -root-owned -noappend -no-progress -quiet -comp zstd -Xcompression-level 19
cat "$start" "$app.img" >"$dir.AppImage"
chmod +x "$dir.AppImage"
rm -rf "$app" "$app.img"
python3 -I release/look_inside.py "$dir.tar.gz" "$dir.AppImage"
ls -l "$dir.tar.gz" "$dir.AppImage"
