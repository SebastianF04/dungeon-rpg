#!/bin/sh
# Downloads the pinned raylib release into third_party.
#   fetch_raylib.sh macos   for the game on a Mac
#   fetch_raylib.sh web     for the game in a browser
set -eu
cd "$(dirname "$0")/.."

VERSION=6.2
case "${1:-}" in
    macos)
        FILE="raylib-${VERSION}_macos.tar.gz"
        SHA256=100437734a44d56ed9d2a1c4b249dbfc6d6cc3477a45e306f9f56fe5f1e2b4ef
        TARGET=third_party/raylib ;;
    web)
        FILE="raylib-${VERSION}_webassembly.zip"
        SHA256=5f77e0cc3f92de2c932e8b69c0b5adfe6d4afde1d313ee075133a5a3ca92e76c
        TARGET=third_party/raylib-web ;;
    *) echo "usage: $0 macos|web" >&2; exit 1 ;;
esac

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
curl -sSfL -o "$TMP/$FILE" "https://github.com/raysan5/raylib/releases/download/$VERSION/$FILE"
echo "$SHA256  $TMP/$FILE" | shasum -a 256 -c -
mkdir -p "$TMP/unpacked" third_party
case "$FILE" in
    *.zip) unzip -q "$TMP/$FILE" -d "$TMP/unpacked" ;;
    *) tar -xmzf "$TMP/$FILE" -C "$TMP/unpacked" ;;
esac
rm -rf "$TARGET"
mv "$TMP"/unpacked/* "$TARGET"
