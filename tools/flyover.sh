#!/usr/bin/env bash
# Render the four scripted camera tracks with the same shaders as the viewer.
set -euo pipefail
cd "$(dirname "$0")/.."
command -v ffmpeg >/dev/null
source tools/vulkan-env.sh
./run.sh --help >/dev/null
mkdir -p build
work="$(mktemp -d "$PWD/.build/movie.XXXXXX")"
trap 'rm -rf "$work"' EXIT
for view in 1 2 3 4; do
    echo "Rendering camera $view"
    .build/release/frog --size 1920x1080 --view "$view" --time 0 --clean --sequence "$work/png" --frames 300 --hz 60 >"$work/render.log" || { tail "$work/render.log"; exit 1; }
    ffmpeg -hide_banner -loglevel error -framerate 60 -i "$work/png/frame-%06d.png" \
        -c:v libx264 -crf 16 -preset fast -pix_fmt yuv420p -vf scale=out_color_matrix=bt709 \
        -colorspace bt709 -color_primaries bt709 -color_trc bt709 "$work/$view.mp4"
    printf "file '%s.mp4'\n" "$view" >> "$work/cuts"
    rm -r "$work/png"
done
ffmpeg -hide_banner -loglevel error -f concat -safe 0 -i "$work/cuts" -c copy -movflags +faststart "$work/alps.mp4"
mv "$work/alps.mp4" "build/Alpine flight.mp4"
echo "Wrote build/Alpine flight.mp4"
