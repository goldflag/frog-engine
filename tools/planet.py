#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "pillow>=11,<14", "h5py>=3.11,<4"]
# ///
"""Prepare the global Earth maps. See planet.md for sources and credits."""

import argparse
import hashlib
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build" / "planet-base"
OUTPUT = ROOT / "data"
PHOTO = (8192, 4096)
DETAIL = (4096, 2048)
NASA = "https://assets.science.nasa.gov/content/dam/science/esd/eo/images/"
GMT = "https://oceania.generic-mapping-tools.org/server/earth/earth_relief/earth_relief_03m_p/"
DAY = (
    NASA + "bmng/bmng-base/july/world.200407.3x21600x10800.jpg",
    "dea8b4dc8a4f93f5f8bce0c8c85a508a178e7901e9ed8e6bf86e6ce7ef6d61e2",
)
NIGHT = (
    NASA + "imagerecords/144000/144897/BlackMarble_2016_3km_gray.jpg",
    "3fbc8aae3529dc1ebfcf3aa9361bd3dfc11d19950a6af6d8ed2df61bd8b0134d",
)
ICE = (
    (
        "https://www.ncei.noaa.gov/data/sea-surface-temperature-optimum-interpolation/"
        "v2.1/access/avhrr/200407/oisst-avhrr-v02r01.20040715.nc"
    ),
    "c4a5b480f6378a5da6865c0d82a642d343b6c833595bffa9efd336cdc0bdc06b",
)
CLOUD = (
    "https://atlas.solarsystemscope.com/textures/download/8k_earth_clouds.jpg",
    "c792eca228989d36ebb45d3ea6ff1198be5e21a25d70d2fbcb2124ffd14ba7f5",
)
# Each GMT name identifies the southwest corner of a 90-degree square.
TILES = {
    "N00W180": "47d244aa8ba6a59574ec80043755dab2bd3673bc195eee2cc2ce4240fde6e57f",
    "N00W090": "e8fb1ae389e074e9b30cba1cd8874907cc43f93c30ca4f63cc8780bcabafa95d",
    "N00E000": "673a2a64c624b204a34a24e801dc72dc89d8f65816419755ad32ea54b1a44645",
    "N00E090": "ee77fee1a162d63976c270532856b5b62717b45f783dd535ce859bc80b96b92e",
    "S90W180": "faacbf6266d36970a03276283de1ba0f0160cb25b0c73cdde0f57c9fe1772cd8",
    "S90W090": "3d0c604cab802b69cb331bd9ada7c823496371f8e636a357768139e0fb8dfd7e",
    "S90E000": "8f24100e0dcf437abc801ff07cd4c83b8b026e90307ec88aa1ce4552c9b85988",
    "S90E090": "3cd5a6d8db16d44b0515aea21efbc63716b7ae931453652eab49c71228b6a9f9",
}


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def fetch(url, checksum, offline):
    target = CACHE / url.rsplit("/", 1)[1]
    if target.is_file() and digest(target) == checksum:
        return target
    if offline:
        raise RuntimeError(f"Missing or invalid offline source: {target}")
    print(f"Fetching {target.name}", flush=True)
    with tempfile.TemporaryDirectory(dir=CACHE) as work:
        part = Path(work) / target.name
        subprocess.run(
            [
                "curl",
                "--fail",
                "--silent",
                "--show-error",
                "--location",
                "--connect-timeout",
                "10",
                "--max-time",
                "120",
                "--retry",
                "2",
                "--max-filesize",
                str(32 * 1024 * 1024),
                "--output",
                str(part),
                url,
            ],
            check=True,
        )
        if digest(part) != checksum:
            raise RuntimeError(f"Source checksum changed: {url}")
        part.replace(target)
    return target


def resample(source, shape, kernel):
    """Wrap the longitude filter across the dateline and stop at the poles."""
    width, height = source.size
    margin = 8  # More than three input radii at every resampling ratio below.
    padded = Image.new(source.mode, (width + 2 * margin, height))
    padded.paste(source.crop((width - margin, 0, width, height)))
    padded.paste(source, (margin, 0))
    padded.paste(source.crop((0, 0, margin, height)), (width + margin, 0))
    return padded.resize(shape, kernel, box=(margin, 0, width + margin, height))


def settle_poles(grid):
    """Make the limiting value independent of longitude in a clamped sampler."""
    for cap in (grid[:4], grid[:-5:-1]):
        for i, row in enumerate(cap):
            weight = i / 4
            row[:] = np.rint(row * weight + row.mean(axis=0) * (1 - weight))
    return grid


def clouds(offline):
    with Image.open(fetch(*CLOUD, offline)) as source:
        layer = resample(source.convert("L"), DETAIL, Image.Resampling.LANCZOS)
    return settle_poles(np.array(layer))


def ice_cover(offline):
    import h5py

    with h5py.File(fetch(*ICE, offline)) as nc:
        # Reorient from south-up, 0…360 degrees to north-up, -180…180.
        fraction = np.roll(nc["ice"][0, 0][::-1], 720, axis=1)
        fraction = np.maximum(fraction, 0).astype(np.float32) * 0.01
    return np.asarray(resample(Image.fromarray(fraction), PHOTO, Image.Resampling.BILINEAR))


def photo(offline):
    # Only the checksum-pinned NASA JPEGs require this higher pixel limit.
    Image.MAX_IMAGE_PIXELS = 21600 * 10800
    with Image.open(fetch(*DAY, offline)) as image:
        # Decode at half resolution for a lower working set, still above target.
        image.draft("RGB", PHOTO)
        rgb = resample(image, PHOTO, Image.Resampling.LANCZOS)
    with Image.open(fetch(*NIGHT, offline)) as image:
        lights = resample(image, PHOTO, Image.Resampling.LANCZOS)
    # Clip low-level JPEG noise before mipmapping the emission channel.
    rgb.putalpha(lights.point(lambda x: max(0, x - 3) * 255 / 252))
    grid = np.array(rgb)
    # Blue Marble depicts open water at the North Pole. Mix sea ice using
    # observed concentrations in matching July imagery. Work in small strips.
    ice = ice_cover(offline)
    snow = np.array([212, 232, 246], dtype=np.float32)
    for y in range(0, PHOTO[1], 64):
        weight = ice[y : y + 64, :, None]
        if not weight.any():
            continue
        strip = grid[y : y + 64, :, :3]
        power = np.square(strip.astype(np.float32))
        strip[:] = np.rint(np.sqrt(power + weight * (snow**2 - power)))
    return settle_poles(grid)


def relief_grid(offline):
    """Return signed heights before the global land and sea filters diverge."""
    mosaic = np.empty((3600, 7200), dtype=np.float32)
    for name, checksum in TILES.items():
        path = fetch(GMT + name + ".earth_relief_03m_p.jp2", checksum, offline)
        with Image.open(path) as tile:
            # Pillow decodes signed JP2 as biased unsigned 16-bit. GMT stores 0.5 m units.
            metres = (np.asarray(tile, dtype=np.float32) - 32768) * 0.5
        row = 0 if name[0] == "N" else 1800
        col = 1800 * ("W180", "W090", "E000", "E090").index(name[3:])
        mosaic[row : row + 1800, col : col + 1800] = metres
    return mosaic


def elevation(offline):
    mosaic = relief_grid(offline)
    # Avoid submarine bathymetry pulling nearby coastal terrain below sea level.
    np.maximum(mosaic, 0, out=mosaic)
    scaled = resample(Image.fromarray(mosaic), DETAIL, Image.Resampling.BICUBIC)
    return settle_poles(np.rint(np.maximum(np.asarray(scaled), 0)).astype("<u2"))


def write(folder, kind, grid):
    target = folder / f"planet.{kind}.bin"
    grid.tofile(target)
    print(f"{target.name}  {target.stat().st_size} bytes  {digest(target)}", flush=True)


def verify(folder):
    def read(name, dtype, shape):
        path = folder / f"planet.{name}.bin"
        if path.stat().st_size != np.prod(shape) * np.dtype(dtype).itemsize:
            raise ValueError(f"Wrong size: {path}")
        return np.memmap(path, dtype=dtype, mode="r", shape=shape)

    heights = read("h16", "<u2", DETAIL[::-1])
    colour = read("rgba", np.uint8, (*PHOTO[::-1], 4))

    cloud = read("clouds", np.uint8, DETAIL[::-1])
    if not (50 < cloud.mean() < 100 and cloud.std() > 40 and cloud.max() > 220):
        raise ValueError("Unexpected cloud density range")
    for grid in (heights, colour, cloud):
        for row in (grid[0], grid[-1]):
            if not np.all(row == row[0]):
                raise ValueError("Polar samples disagree at the same point")

    def sample(lat, lon):
        u, v = (lon + 180) / 360, (90 - lat) / 180
        h = heights[int(v * DETAIL[1]), int(u * DETAIL[0])]
        rgba = colour[int(v * PHOTO[1]), int(u * PHOTO[0])]
        print(f"  {lat:7.2f} {lon:7.2f}   {h:4d} m  RGBA {rgba}")
        return h, tuple(map(int, rgba))

    if not 6000 < heights.max() < 8900:
        raise ValueError("Unexpected global relief range")
    for lat, lon, low, high in [
        (27.99, 86.93, 5200, 8200),  # Everest
        (46.58, 8.00, 1700, 4000),  # Eiger
        (-16.48, -68.15, 2800, 5300),  # La Paz
        (-80.00, 110.0, 2200, 4600),  # Antarctic ice sheet
    ]:
        h, _ = sample(lat, lon)
        if not low <= h <= high:
            raise ValueError(f"Unexpected height at {lat}, {lon}")
    for lat, lon in [(48.86, 2.35), (35.69, 139.69), (40.73, -73.99), (-33.87, 151.21)]:
        _, (_, _, _, light) = sample(lat, lon)
        if light < 100:
            raise ValueError(f"Missing city lights at {lat}, {lon}")
    h, (r, g, b, light) = sample(89.99, 0)
    if h or light or not 180 < r < g < b:
        raise ValueError("Missing Arctic sea ice")
    for lon in (-179.99, 179.99):
        height, (r, g, b, light) = sample(0, lon)
        if height or light or not r < g < b:
            raise ValueError("Wrong dateline or open ocean sample")
    _, (r, g, b, light) = sample(25, 5)
    if not r > g > b or light > 20:
        raise ValueError("Wrong desert colour or excessive light noise")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Use only cached sources")
    parser.add_argument("--verify", action="store_true", help="Check existing outputs only")
    args = parser.parse_args()
    if args.verify:
        verify(OUTPUT)
        return
    CACHE.mkdir(parents=True, exist_ok=True)
    OUTPUT.mkdir(parents=True, exist_ok=True)
    # A partial download or failed check must leave an existing bake usable.
    with tempfile.TemporaryDirectory(dir=OUTPUT) as directory:
        staging = Path(directory)
        write(staging, "clouds", clouds(args.offline))
        write(staging, "h16", elevation(args.offline))
        write(staging, "rgba", photo(args.offline))
        verify(staging)
        for path in staging.glob("planet.*.bin"):
            path.replace(OUTPUT / path.name)


if __name__ == "__main__":
    main()
