"""Stage the same world, shaders and attribution for every desktop package."""

import argparse
import shutil
import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SHADERS = sorted(
    path.name
    for path in (ROOT / "shaders").iterdir()
    if path.suffix in {".vert", ".frag", ".comp"}
)
# Include the source and reconstruction notes for every packaged region.
CREDITS = tuple(sorted(path.stem for path in (ROOT / "tools").glob("*.md")
                       if path.stem not in {"linux", "windows"}))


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
            if layer == "foliage" and packed.stat().st_size == block_bytes(2 * w, h):
                w *= 2
            sizes[packed.name] = block_bytes(w, h)
        else:
            if layer == "foliage" and raw.is_file() and raw.stat().st_size == 2 * w * h * 4:
                w *= 2
            sizes[raw.name] = w * h * 4

    if (data / "sky.rgba.bin").is_file():
        sizes["sky.rgba.bin"] = 1024 * 1024 * 4
    runways = data / "runways.bin"
    if runways.is_file():
        with runways.open("rb") as stream:
            header = stream.read(16)
        if len(header) != 16:
            raise ValueError(f"Truncated runway survey {runways}")
        magic, stride, count, _ = struct.unpack("<4sIII", header)
        if magic != b"FRA1" or stride != 36 or not 0 < count <= 30000:
            raise ValueError(f"Invalid runway survey {runways}")
        sizes[runways.name] = 16 + stride * count
    canopy = data / "canopy-height.bin"
    if canopy.is_file():
        raw = canopy.read_bytes()
        if len(raw) < 16:
            raise ValueError(f"Truncated canopy {canopy}")
        magic, pages, count, crc = struct.unpack_from("<4sIII", raw)
        if (magic != b"FCH1" or not 0 < pages <= 4096 or count > min(4_000_000, 32768 * pages)
                or len(raw) != 16 + 8200 * pages + 4 * count or crc != zlib.crc32(raw[16:])):
            raise ValueError(f"Damaged canopy {canopy}")
        sizes[canopy.name] = len(raw)
    for coastal in (data / "coastal-relief.bin", data / "shallow-banks.bin"):
        if not coastal.is_file():
            continue
        with coastal.open("rb") as stream:
            header = stream.read(16)
            if len(header) != 16:
                raise ValueError(f"Truncated survey {coastal}")
            magic, count, size, crc = struct.unpack("<4sIII", header)
            compatible = magic in (b"FCB1", b"FCB2") or (
                magic == b"FCB3" and coastal.name == "shallow-banks.bin"
            )
            if not compatible or not 0 < count <= 4096:
                raise ValueError(f"Invalid survey header {coastal}")
            directory = stream.read(count * 24)
            if len(directory) != count * 24 or zlib.crc32(directory) != crc:
                raise ValueError(f"Damaged survey index {coastal}")
            sizes[coastal.name] = size
    night = data / "night-radiance.bin"
    if night.is_file():
        with night.open("rb") as stream:
            header = stream.read(24)
            index = stream.read(12 * 180 * 90)
        if len(header) != 24 or len(index) != 12 * 180 * 90:
            raise ValueError(f"Truncated radiance atlas {night}")
        *params, checksum = struct.unpack("<4sIIIII", header)
        if params != [b"FVN1", 180, 90, 512, 16] or zlib.crc32(index) != checksum:
            raise ValueError(f"Invalid radiance atlas {night}")
        offset, length, _ = struct.unpack_from("<III", index, len(index) - 12)
        sizes[night.name] = offset + length
    manhattan = data / "manhattan-survey.bin"
    if manhattan.is_file():
        with manhattan.open("rb") as stream:
            header = stream.read(16)
        if len(header) != 16:
            raise ValueError(f"Truncated Manhattan survey {manhattan}")
        magic, pages, length, _ = struct.unpack("<4sIII", header)
        if magic != b"FMS2" or not 0 < pages <= 96 or not pages * 10 <= length <= (8 << 20):
            raise ValueError(f"Invalid Manhattan survey {manhattan}")
        sizes[manhattan.name] = 16 + length
    park = data / "central-park.bin"
    if park.is_file():
        with park.open("rb") as stream:
            header = stream.read(16)
        if len(header) != 16:
            raise ValueError(f"Truncated Central Park survey {park}")
        magic, cells, count, _ = struct.unpack("<4sIII", header)
        if magic not in (b"FCP1", b"FCP2") or cells != 208 * 1024 or not 0 < count <= 22000:
            raise ValueError(f"Invalid Central Park survey {park}")
        sizes[park.name] = 16 + cells * 2 + count * 6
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
        if (data / "bay.coast.bin").is_file():
            sizes["bay.coast.bin"] = 2048 * 2048 * 4
        if (data / "bay.outcrops.bin").is_file():
            sizes["bay.outcrops.bin"] = 1024 * 1024 * 8
        if (data / "bay.detail.bin").is_file():
            sizes["bay.detail.bin"] = 1024 + block_bytes(8192, 8192)
        streets = data / "bay.streets.bin"
        if streets.is_file():
            with streets.open("rb") as file:
                header = file.read(32)
            if len(header) != 32 or header[:4] != b"BST1":
                raise SystemExit(f"Invalid street catalog {streets}")
            words = struct.unpack_from("<I", header, 4)[0]
            if not 8 <= words <= 2 * 1024 * 1024:
                raise SystemExit(f"Invalid street catalog size {streets}")
            sizes[streets.name] = words * 4
        buildings = data / "bay.buildings.bin"
        if buildings.is_file():
            with buildings.open("rb") as file:
                head = file.read(16)
            if len(head) != 16 or head[:4] != b"FB03":
                raise SystemExit(f"Invalid building pack {buildings}")
            count, vertices, indices = struct.unpack_from("<III", head, 4)
            sizes[buildings.name] = 16 + 40 * count + 8 * vertices + 4 * indices
            houses = data / "bay.houses.bin"
            if houses.is_file():
                sizes[houses.name] = 12 + count
    for layer in ["bay", "bay.street", "swiss", "fuji"]:
        trees = data / ("bay.street-trees.bin" if layer == "bay.street" else f"{layer}.trees.bin")
        if trees.is_file():
            size = trees.stat().st_size
            limit = 200_000 if layer == "bay.street" else 5_000_000
            if not size or size % 8 or size > limit * 8:
                raise SystemExit(f"Invalid forest pack {trees}")
            sizes[trees.name] = size
            color("foliage", 2048, 2048)
    ficus = data / "bay.ficus.bin"
    if ficus.is_file() and "bay.street-trees.bin" in sizes:
        count = sizes["bay.street-trees.bin"] // 8
        sizes[ficus.name] = 12 + (count + 7) // 8
    surface = data / "surface.bc7.bin"
    if surface.is_file():
        unit = block_bytes(1024, 1024)
        sizes[surface.name] = (16 if surface.stat().st_size == 16 * unit else 32 * unit)
    water = data / "ocean.bc7.bin"
    if water.is_file():
        sizes[water.name] = 2 * block_bytes(4096, 2048)
    rooms = data / "rooms.bc7.bin"
    if rooms.is_file():
        sizes[rooms.name] = 36 * block_bytes(1024, 512)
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
    for tile in [
        *(data / "starter").glob("*/*/*.frog"),
        *(data / "starter").glob("grade.bin"),
        *(data / "vectors").glob("*/*/*.city"),
    ]:
        target = dest / "data" / tile.relative_to(data)
        target.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(tile, target)

    credits = dest / "Credits"
    shutil.copy2(ROOT / "LICENSE", credits)
    shutil.copy2(ROOT / "third_party/libwebp-COPYING.txt", credits)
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
