#!/bin/sh
# Build a release archive: scripts/package.sh [VERSION]
# Produces dist/knight-VERSION-OS-ARCH.tar.gz and a .sha256 file next to it.
set -e
version=${1:-$(sed -n 's/#define ENGINE_VERSION "\(.*\)"/\1/p' src/uci.h)}
os=$(uname -s | tr 'A-Z' 'a-z')
arch=$(uname -m)
name="knight-$version-$os-$arch"

make clean >/dev/null
make knight >/dev/null
rm -rf "dist/$name"
mkdir -p "dist/$name/book" "dist/$name/docs" "dist/$name/man/man1"
cp knight "dist/$name/"
cp book/knight.kbk book/openings.txt "dist/$name/book/"
cp docs/*.md "dist/$name/docs/"
cp docs/knight.1 "dist/$name/man/man1/"
cp LICENSE README.md CHANGELOG.md "dist/$name/"
tar -czf "dist/$name.tar.gz" -C dist "$name"
(cd dist && sha256sum "$name.tar.gz" > "$name.tar.gz.sha256")
rm -rf "dist/$name"
echo "dist/$name.tar.gz"
cat "dist/$name.tar.gz.sha256"
