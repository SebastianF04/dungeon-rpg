#!/bin/sh
# Downloads the pinned raylib release for macOS into third_party/raylib.
set -eu
cd "$(dirname "$0")/.."

VERSION=6.2
SHA256=100437734a44d56ed9d2a1c4b249dbfc6d6cc3477a45e306f9f56fe5f1e2b4ef
URL="https://github.com/raysan5/raylib/releases/download/$VERSION/raylib-${VERSION}_macos.tar.gz"

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
curl -sSfL -o "$TMP/raylib.tar.gz" "$URL"
echo "$SHA256  $TMP/raylib.tar.gz" | shasum -a 256 -c -
mkdir -p third_party/raylib
tar -xmzf "$TMP/raylib.tar.gz" -C third_party/raylib --strip-components 1
