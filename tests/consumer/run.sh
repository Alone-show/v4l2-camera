#!/bin/sh
# Installs the SDK into a temporary prefix and builds both CMake consumers.
# Usage: tests/consumer/run.sh [/tmp/install-prefix]
set -eu

here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$here/../.." && pwd)
prefix=${1:-/tmp/cpmedia-camera-install}

echo "== configure SDK (prefix: $prefix)"
cmake -S "$root" -B "$root/build-consumer-sdk" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" \
    -DCPMEDIA_BUILD_TESTS=OFF \
    -DCPMEDIA_BUILD_EXAMPLES=OFF
cmake --build "$root/build-consumer-sdk" -j"$(nproc 2>/dev/null || echo 2)"
cmake --install "$root/build-consumer-sdk"

echo "== build core consumer"
cmake -S "$here" -B "$here/build" -DCMAKE_PREFIX_PATH="$prefix"
cmake --build "$here/build"
LD_LIBRARY_PATH="$prefix/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" "$here/build/consumer"

echo "== build widgets consumer"
cmake -S "$here/../consumer-widgets" -B "$here/build-widgets" -DCMAKE_PREFIX_PATH="$prefix"
cmake --build "$here/build-widgets"

echo "consumer smoke test passed"
