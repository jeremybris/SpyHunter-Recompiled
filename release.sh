#!/bin/sh
# Linux release: ./release.sh [version] [--llvm <dir>] makes SpyHunter-<version>-Linux-x64.tar.xz from the Linux build.
# No game code goes in it: the first start builds that from the player's copy.
# --llvm names an LLVM install (the folder with bin/clang and bin/ld.lld). Both go into compiler/llvm with the
# libraries they load, so the player needs no compiler; without it the release uses the player's clang. Take it from,
# and run this on, the oldest system the release should run on (LLVM 15 of Ubuntu 22.04: glibc 2.35).
set -e
cd "$(dirname "$0")"
VERSION=
LLVM=
while [ $# -gt 0 ]; do
    case "$1" in
        --llvm) LLVM="${2:?--llvm needs a folder}"; shift ;;
        *) VERSION="$1-" ;;
    esac
    shift
done
NAME="SpyHunter-${VERSION}Linux-x64"
OUT=${OUT:-out/build/linux-release}
{ [ -x "$OUT/SpyHunter" ] && [ -x "$OUT/SpyHunterClassic" ]; } || ./build.sh
SDK=${SDK:-$(cat "$OUT/sdk_dir.txt")}
STAGE=$(mktemp -d)
trap 'rm -r "$STAGE"' EXIT
DIR="$STAGE/$NAME"
mkdir -p "$DIR/assets" "$DIR/compiler"
# RecompLauncher reads recomplauncher.json from the top of the archive, beside the program
cp "$OUT/SpyHunter" "$OUT/SpyHunterClassic" "$OUT/libdxcompiler.so" "$OUT/libdxil.so" recomplauncher.json README.md LICENSE \
    "$SDK/THIRD_PARTY.txt" "$DIR/"
# the compiler folder without its work folder
for part in xbe_recomp config include xdk; do cp -r "$OUT/compiler/$part" "$DIR/compiler/"; done
cp "$SDK/LICENSE" "$DIR/compiler/"
strip "$DIR/SpyHunter" "$DIR/SpyHunterClassic" "$DIR/compiler/xbe_recomp"
if [ -n "$LLVM" ]; then
    mkdir -p "$DIR/compiler/llvm/bin" "$DIR/compiler/llvm/lib"
    for tool in clang ld.lld; do
        cp -L "$LLVM/bin/$tool" "$DIR/compiler/llvm/bin/$tool"
        # they look for their libraries in ../lib; what those load in turn the game points them to
        readelf -d "$DIR/compiler/llvm/bin/$tool" | grep -q 'ORIGIN/../lib' ||
            { echo "$tool does not look for its libraries in ../lib: this LLVM cannot be bundled."; exit 1; }
        # all but the C and C++ runtimes, which each system has its own of
        LD_LIBRARY_PATH="$LLVM/lib" ldd "$LLVM/bin/$tool" > "$STAGE/ldd.txt"
        if grep "not found" "$STAGE/ldd.txt"; then exit 1; fi
        awk '$3 ~ /^\// { print $3 }' "$STAGE/ldd.txt" | while read -r lib; do
            case "$(basename "$lib")" in
                libc.so.* | libm.so.* | libdl.so.* | libpthread.so.* | librt.so.* | libstdc++.so.* | libgcc_s.so.*) ;;
                *)
                    cp -L "$lib" "$DIR/compiler/llvm/lib/"
                    # its license, where the system's package has it
                    pkg=$(dpkg -S "*/$(basename "$lib")" 2>/dev/null | head -n 1 | cut -d: -f1)
                    if [ -f "/usr/share/doc/$pkg/copyright" ]; then
                        mkdir -p "$DIR/compiler/llvm/licenses"
                        cp -L "/usr/share/doc/$pkg/copyright" "$DIR/compiler/llvm/licenses/$pkg.txt"
                    fi ;;
            esac
        done
    done
    cp "$SDK/tools/LLVM-LICENSE.txt" "$DIR/compiler/llvm/"
fi
find "$DIR" -type f -exec chmod 644 {} +
chmod 755 "$DIR/SpyHunter" "$DIR/SpyHunterClassic" "$DIR/compiler/xbe_recomp"
[ -z "$LLVM" ] || chmod 755 "$DIR/compiler/llvm/bin/"*
BAD=$(find "$DIR" -name 'SpyHunter*.so' -o -iname '*.xbe' -o -iname '*.iso' -o -path '*/work/*' -o -path '*/generated/*')
[ -z "$BAD" ] || { echo "Files made from the game in the package: $BAD"; exit 1; }
rm -f "$NAME.tar.xz"
XZ_OPT=-T4 tar -C "$STAGE" --owner=0 --group=0 -cJf "$NAME.tar.xz" "$NAME"
echo "$NAME.tar.xz"
