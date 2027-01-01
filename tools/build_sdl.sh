#!/bin/sh
# Builds vendored/SDL as a static library into build/sdl/, which package.blood links. Takes minutes the first time.
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
out=$root/build/sdl
lib=$out/libSDL3.a
stamp=$out/.built

# The stamp, not the library, records the last build: cmake leaves the library's time alone when nothing in it changes.
if [ -f "$lib" ] && [ -f "$stamp" ] && [ -z "$(find "$root/vendored/SDL" "$0" -newer "$stamp" -print | head -n 1)" ]; then
    echo "up to date: $lib"
    exit 0
fi

cmake -S "$root/vendored/SDL" -B "$out" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=15.0 \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF -DSDL_OPENGL=OFF
cmake --build "$out" -j 4
touch "$stamp"
echo "built: $lib"
