"""Stage the same world, shaders and attribution for every desktop package."""

import argparse
import shutil
import struct
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHADERS = sorted(
    path.name
    for path in (ROOT / "shaders").iterdir()
    if path.suffix in {".vert", ".frag", ".comp"}
)
CREDITS = (
    "alps",
    "swiss",
    "planet",
    "tiles",
    "starter",
    "places",
    "bay_surface",
    "city_buildings",
    "landmarks",
    "traffic",
    "watercraft",
    "landcover",
    "foliage",
)


def block_bytes(w, h):
    """BC5/7 occupy one byte per pixel, stopping at the last complete 4x4 block."""
    return sum(
        (w >> level) * (h >> level) for level in range(min(w, h).bit_length() - 2)
    )


def runtime_sizes(data):
    sizes = {
        "hud.r8": 1024 * 512,
        "planet.h16.bin": 4096 * 2048 * 2,
        "planet.clouds.bin": 4096 * 2048,
    }

    def color(layer, w, h):
        packed = data / f"{layer}.bc7.bin"
        raw = data / f"{layer}.rgba.bin"
        if packed.is_file() and (
            not raw.is_file() or packed.stat().st_mtime_ns >= raw.stat().st_mtime_ns
        ):
            sizes[packed.name] = block_bytes(w, h)
        else:
            sizes[raw.name] = w * h * 4

    color("planet", 8192, 4096)
    for layer in ["alps", "swiss"]:
        if (data / f"{layer}.h16.bin").is_file():
            sizes[f"{layer}.h16.bin"] = 4096 * 4096 * 2
            color(layer, 4096, 4096)
    if (data / "bay.h16.bin").is_file():
        for name in ["h16", "skyline"]:
            sizes[f"bay.{name}.bin"] = 4096 * 4096 * 2
        for name in ["photo", "downtown", "roads"]:
            sizes[f"bay.{name}.bin"] = block_bytes(8192, 8192)
        sizes["bay.ground.bin"] = block_bytes(4096, 4096)
        if (data / "bay.detail.bin").is_file():
            sizes["bay.detail.bin"] = 1024 + block_bytes(8192, 8192)
        buildings = data / "bay.buildings.bin"
        if buildings.is_file():
            with buildings.open("rb") as file:
                head = file.read(16)
            if len(head) != 16 or head[:4] != b"FB03":
                raise SystemExit(f"Invalid building pack {buildings}")
            count, vertices, indices = struct.unpack_from("<III", head, 4)
            sizes[buildings.name] = 16 + 40 * count + 8 * vertices + 4 * indices
    for layer in ["bay", "swiss", "fuji"]:
        trees = data / f"{layer}.trees.bin"
        if trees.is_file():
            size = trees.stat().st_size
            if not size or size % 8 or size > 5_000_000 * 8:
                raise SystemExit(f"Invalid forest pack {trees}")
            sizes[trees.name] = size
            color("foliage", 2048, 2048)
    return sizes


def stage_runtime(release, dest):
    for part in ["shaders", "data", "Credits"]:
        (dest / part).mkdir(parents=True, exist_ok=True)
    for name in SHADERS:
        shutil.copy2(release / "shaders" / (name + ".spv"), dest / "shaders")

    data = ROOT / "data"
    for name, length in runtime_sizes(data).items():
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
    for name in CREDITS:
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
