#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
source tools/vulkan-env.sh
dir=.build/release
if [[ ! -f "$dir/build.ninja" ]]; then
    cmake -S . -B "$dir" -G Ninja -DCMAKE_BUILD_TYPE=Release
fi
cmake --build "$dir" --target frog
exec "$dir/frog" "$@"
