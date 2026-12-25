#!/bin/sh
# The Linux release as an AppImage: ./appimage.sh SpyHunter-<version>-Linux-x64.tar.xz --runtime <file>
# Repacks the archive release.sh made, so both downloads hold the same files. Needs mksquashfs (squashfs-tools), and the
# small program an AppImage starts with, runtime-x86_64 of this release:
# https://github.com/AppImage/type2-runtime/releases/tag/20251108
RUNTIME_SHA256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d
set -e
ARCHIVE=
RUNTIME=
while [ $# -gt 0 ]; do
    case "$1" in
        --runtime) RUNTIME=$(realpath "${2:?--runtime needs a file}"); shift ;;
        *) ARCHIVE=$(realpath "$1") ;;
    esac
    shift
done
[ -f "$ARCHIVE" ] && [ -f "$RUNTIME" ] || { echo "Usage: ./appimage.sh <archive.tar.xz> --runtime <runtime-x86_64>"; exit 1; }
echo "$RUNTIME_SHA256  $RUNTIME" | sha256sum -c --quiet || { echo "This is not the runtime named in appimage.sh."; exit 1; }
cd "$(dirname "$0")"
NAME=$(basename "$ARCHIVE" .tar.xz)
STAGE=$(mktemp -d)
trap 'rm -r "$STAGE"' EXIT
DIR="$STAGE/AppDir"
mkdir -p "$DIR/usr"
# the files keep their times: the game tells by its program's whether the code it built is still current
tar -C "$STAGE" -xf "$ARCHIVE"
mv "$STAGE/$NAME" "$DIR/usr/bin"
rmdir "$DIR/usr/bin/assets"
# RecompLauncher reads recomplauncher.json from the top of the AppImage
mv "$DIR/usr/bin/recomplauncher.json" "$DIR/usr/bin/README.md" "$DIR/usr/bin/LICENSE" "$DIR/usr/bin/THIRD_PARTY.txt" "$DIR/"
cp packaging/linux/AppRun packaging/linux/SpyHunter.desktop packaging/linux/SpyHunter.svg "$DIR/"
ln -s SpyHunter.svg "$DIR/.DirIcon"
chmod 755 "$DIR" "$DIR/usr" "$DIR/AppRun"
chmod 644 "$DIR/SpyHunter.desktop" "$DIR/SpyHunter.svg"
mksquashfs "$DIR" "$STAGE/image" -root-owned -noappend -no-xattrs -comp zstd -Xcompression-level 19 -b 1M -quiet -no-progress
cat "$RUNTIME" "$STAGE/image" > "$NAME.AppImage"
chmod 755 "$NAME.AppImage"
echo "$NAME.AppImage"
