"""Stage the same world, shaders and attribution for every desktop package."""

import argparse
import shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHADERS = ("sky.vert", "sky.frag", "terrain.vert", "terrain.frag", "hud.vert", "hud.frag")


def stage_runtime(release, dest):
    for part in ["shaders", "data", "Credits"]:
        (dest / part).mkdir(parents=True, exist_ok=True)
    for name in SHADERS:
        shutil.copy2(release / "shaders" / (name + ".spv"), dest / "shaders")

    data = ROOT / "data"
    sizes = {
        "hud.r8": 1024 * 512,
        "planet.h16.bin": 4096 * 2048 * 2,
        "planet.rgba.bin": 8192 * 4096 * 4,
        "planet.clouds.bin": 4096 * 2048,
    }
    for layer in ["alps", "swiss"]:
        if (data / f"{layer}.h16.bin").exists():
            sizes[f"{layer}.h16.bin"] = 4096 * 4096 * 2
            sizes[f"{layer}.rgba.bin"] = 4096 * 4096 * 4
    for name, length in sizes.items():
        source = data / name
        if not source.is_file() or source.stat().st_size != length:
            raise SystemExit(f"Missing or invalid asset {source}")
        shutil.copy2(source, dest / "data")
    shutil.copy2(data / "hud-Inter-OFL.txt", dest / "data")
    if (data / "places.tsv").is_file():
        shutil.copy2(data / "places.tsv", dest / "data")
    for tile in (data / "starter").glob("*/*/*.frog"):
        target = dest / "data" / tile.relative_to(data)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(tile, target)

    credits = dest / "Credits"
    shutil.copy2(ROOT / "LICENSE", credits)
    for name in ["alps", "swiss", "planet", "tiles", "starter", "places"]:
        shutil.copy2(ROOT / f"tools/{name}.md", credits)
    stb = ROOT / "third_party/stb_image.h"
    notice = stb.read_text().rsplit("/*", 1)[-1].split("*/")[0].strip()
    if "Permission is hereby granted" not in notice:
        raise SystemExit("Check the license notice in third_party/stb_image.h")
    (credits / "stb_image.txt").write_text(notice + "\n")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("release", type=Path)
    parser.add_argument("dest", type=Path)
    args = parser.parse_args()
    stage_runtime(args.release, args.dest)
