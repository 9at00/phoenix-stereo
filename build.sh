#!/bin/sh
set -e
cd "$(dirname "$0")/src"
PLUGIN_URL=${PLUGIN_URL:-https://github.com/w8fyz/phoenix-stereo/releases/download/v1.0/phoenix-stereo.dll}
CC="${ZIG:-zig} cc -target x86_64-windows-gnu -O2 -s -Wall -Wextra -Wno-missing-field-initializers"
mkdir -p ../dist
$CC -Wl,--subsystem,windows main.c ui.c install.c settings.c engine.c app.rc -o ../dist/phoenix-stereo.exe \
  -lgdi32 -luser32 -ladvapi32 -lshell32
$CC -shared plugin.c install.c settings.c engine.c -o ../dist/phoenix-stereo.dll -ladvapi32
rm -f ../dist/*.pdb ../dist/*.lib
sha=$(sha256sum ../dist/phoenix-stereo.dll | cut -d' ' -f1)
sed -e "s|@URL@|$PLUGIN_URL|" -e "s|@SHA256@|$sha|" ../sunbird/phoenix-stereo.js > ../dist/phoenix-stereo.js
ls -l ../dist
