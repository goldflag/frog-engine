#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "pillow>=11,<14", "pmtiles>=3.4,<4"]
# ///
"""Bake the Eiger inset and optionally match the regional Alps to its imagery."""

import argparse
import math
import re
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from io import BytesIO
from pathlib import Path

import alps
import numpy as np
from alps import EARTH, LAT, LON, OUTPUT, ROOT, N
from PIL import Image
from pmtiles.tile import (
    deserialize_directory,
    deserialize_header,
    find_tile,
    zxy_to_tileid,
)

CACHE = ROOT / ".build" / "swiss"
ORTHO = "https://data.geo.admin.ch/ch.swisstopo.swissimage/swissimage/ch.swisstopo.swissimage_3857_0.5.pmtiles"
TERRAIN = "https://download.mapterhorn.com/6-33-22.pmtiles"
MAX_RANGE = 4 * 1024 * 1024
EXTENT = 24576
REGIONAL_SIZE = 3072  # central 96 km of the 128 km map, at 31.25 m


def replace(path, data):
    with tempfile.NamedTemporaryFile(
        dir=path.parent, suffix=".tmp", delete=False
    ) as tmp:
        tmp.write(data)
    Path(tmp.name).replace(path)


class Archive:
    """Hold one archive revision per source so a resumed bake cannot mix offsets."""

    def __init__(self, url, offline):
        self.url, self.offline = url, offline
        self.cache = CACHE / Path(url).stem
        self.cache.mkdir(parents=True, exist_ok=True)
        stamp = self.cache / "etag.txt"
        if not stamp.exists():
            if offline:
                raise RuntimeError(f"No local archive index for {url}")
            headers = subprocess.check_output(
                ["curl", "-fsSLI", "--max-time", "20", url]
            )
            etag = re.findall(rb'(?im)^etag:\s*("[^"\r\n]+")', headers)
            if not etag:
                raise RuntimeError(f"Missing archive ETag for {url}")
            replace(stamp, etag[-1])
        self.tag = stamp.read_text()
        self._directories = {}
        self.header = deserialize_header(self.read(0, 127))

    def read(self, start, length):
        if start < 0 or not 0 < length <= MAX_RANGE:
            raise ValueError("Invalid archive range")
        path = self.cache / f"{start}-{length}"
        if path.exists() and path.stat().st_size == length:
            return path.read_bytes()
        if self.offline:
            raise RuntimeError(f"Missing cache block {path}")
        data = subprocess.check_output(
            [
                "curl",
                "-fsSL",
                "--retry",
                "2",
                "--max-time",
                "45",
                "--max-filesize",
                str(length),
                "-H",
                f"If-Match: {self.tag}",
                "--range",
                f"{start}-{start + length - 1}",
                self.url,
            ]
        )
        if len(data) != length:
            raise ValueError(f"Truncated download from {self.url}")
        replace(path, data)
        return data

    def directory(self, start, length):
        key = (start, length)
        if key not in self._directories:
            self._directories[key] = deserialize_directory(self.read(start, length))
        return self._directories[key]

    def locate(self, z, x, y):
        key = zxy_to_tileid(z, x, y)
        directory = self.directory(
            self.header["root_offset"], self.header["root_length"]
        )
        for _ in range(4):
            entry = find_tile(directory, key)
            if not entry:
                break
            if entry.run_length:
                return (
                    self.header["tile_data_offset"] + entry.offset,
                    entry.length,
                    x,
                    y,
                )
            directory = self.directory(
                self.header["leaf_directory_offset"] + entry.offset, entry.length
            )
        raise ValueError(f"Missing tile {z}/{x}/{y} in {self.url}")


def contiguous(tiles):
    """Coalesce nearby tiles in Hilbert order, keeping each read below four MiB."""
    groups = []
    for tile in sorted(tiles):
        pos, size, _, _ = tile
        if groups:
            lo, hi, batch = groups[-1]
            if pos - hi <= 32768 and pos + size - lo <= MAX_RANGE:
                batch.append(tile)
                groups[-1] = (lo, pos + size, batch)
                continue
        groups.append((pos, pos + size, [tile]))
    return groups


def mosaic(heights, offline, *, regional=False):
    # 256 px JPEG at z12/z15 for SWISSIMAGE, 512 px at z14 for Mapterhorn.
    zoom, size = (14, 512) if heights else (12 if regional else 15, 256)
    side = REGIONAL_SIZE if regional else N
    extent = alps.EXTENT * side / N if regional else EXTENT
    world = size << zoom
    half = extent / 2 / EARTH
    span = half / math.cos(math.radians(LAT))
    west = world * (0.5 + (math.radians(LON) - span) / math.tau)
    east = world * (0.5 + (math.radians(LON) + span) / math.tau)

    def edge_y(row):
        lat = math.radians(LAT) + (1 - 2 * row / side) * half
        return world * (0.5 - math.asinh(math.tan(lat)) / math.tau)

    xs = range(int(west // size), math.ceil(east / size))
    ys = range(int(edge_y(0) // size), math.ceil(edge_y(side) / size))
    source = Archive(TERRAIN if heights else ORTHO, offline)
    groups = contiguous(source.locate(zoom, x, y) for x in xs for y in ys)
    total = sum(end - start for start, end, _ in groups)
    if total > 80 * 1024**2 or len(groups) > 128:
        raise ValueError("Inset extraction exceeds the download budget")
    print(
        f"{source.cache.name}: {len(xs) * len(ys)} tiles in {len(groups)} ranges, {total / 1024**2:.1f} MiB",
        flush=True,
    )
    grid = Image.new("F" if heights else "RGB", (len(xs) * size, len(ys) * size))

    def load(group):
        start, end, tiles = group
        return start, source.read(start, end - start), tiles

    with ThreadPoolExecutor(max_workers=2) as pool:
        for start, data, tiles in pool.map(load, groups):
            for pos, length, x, y in tiles:
                blob = data[pos - start : pos - start + length]
                with Image.open(BytesIO(blob)) as tile:
                    if tile.size != (size, size):
                        raise ValueError(f"Unexpected tile size {tile.size}")
                    img = tile.convert("RGB")
                    if heights:
                        r, g, b = np.asarray(img, dtype=np.float32).transpose(2, 0, 1)
                        h = r * 256 + g + b / 256 - 32768
                        if h.min() < 0 or h.max() > 5000:
                            raise ValueError(f"Invalid DEM data in {zoom}/{x}/{y}")
                        img = Image.fromarray(h)
                    grid.paste(img, ((x - xs.start) * size, (y - ys.start) * size))
    x0, y0 = xs.start * size, ys.start * size
    out = Image.new(grid.mode, (side, side))
    # Lanczos sharpens the colour but can invent ledges at the foot of a cliff.
    kernel = Image.Resampling.BILINEAR if heights else Image.Resampling.LANCZOS
    for j in range(0, side, 32):
        box = (west - x0, edge_y(j) - y0, east - x0, edge_y(j + 32) - y0)
        out.paste(grid.resize((side, 32), kernel, box=box), (0, j))
    if heights:
        return np.rint(np.asarray(out)).astype("<u2")
    return np.asarray(out.convert("RGBA"))


def regional_ortho(offline):
    # Always start from the original EOX tiles, never the last blended bake.
    # The Alps tool cached these when building the terrain. A cache miss
    # should not trigger 1,560 unexpected downloads.
    dem = np.memmap(OUTPUT / "alps.h16.bin", "<u2", "r", shape=(N, N))
    base = alps.imagery(None, True).copy()
    photo = mosaic(False, offline, regional=True)
    size = REGIONAL_SIZE
    margin = (N - size) // 2
    region = base[margin:-margin, margin:-margin]
    terrain = dem[margin:-margin, margin:-margin]

    def fade(t):
        f = np.clip(t, 0, 1)
        return f * f * (3 - 2 * f)

    # Fade continuously back to satellite colour before the chart edge.
    # Retain the cloudless mosaic over northern Italy. SWISSIMAGE outside
    # the main survey has abrupt colour changes and patches of cloud there.
    x = (np.arange(size, dtype=np.float32) + 0.5 - size / 2) * (alps.EXTENT / N / 1000)
    lateral = fade((48 - np.abs(x)) / 20)
    south = 36 - 15 * fade((x - 5) / 18)
    for j in range(0, size, 64):
        z = x[j : j + 64, None]
        weight = lateral * fade((48 + z) / 20) * fade((south - z) / 14)
        # In the lower valleys the two surveys use different vegetation
        # colours. Keep the satellite palette away from the inner chart.
        core = fade((23 - np.maximum(np.abs(x), np.abs(z))) / 14)
        alpine = fade((terrain[j : j + 64].astype(np.float32) - 490) / 1470)
        weight *= 0.22 + 0.78 * np.maximum(core, alpine)
        src = photo[j : j + 64, :, :3].astype(np.float32)
        dst = region[j : j + 64, :, :3]
        dst[:] = np.rint(dst + weight[:, :, None] * (src - dst))
    return base


def verify_regional():
    alps.verify()
    rgba = np.memmap(OUTPUT / "alps.rgba.bin", np.uint8, "r", shape=(N, N, 4))
    # The 2016 satellite map alone clips a fifth of the crest to white.
    # Check that moraine and snowfield detail made it into the blend.
    summit = rgba[1680:2400, 1680:2400, :3]
    clipped = np.mean(summit.min(axis=2) >= 245)
    if clipped > 0.05:
        raise ValueError("Missing SWISSIMAGE coverage on the main divide")
    print(f"  Near-white coverage in the central 22.5 km: {clipped:.2%}")


def verify():
    def read(typ, dtype, shape):
        path = OUTPUT / f"swiss.{typ}.bin"
        if path.stat().st_size != np.prod(shape) * np.dtype(dtype).itemsize:
            raise ValueError(f"Wrong size for {path}")
        return np.memmap(path, dtype=dtype, mode="r", shape=shape)

    h = read("h16", "<u2", (N, N))
    a = read("rgba", np.uint8, (N, N, 4))
    if h.min() < 400 or h.max() > 4500 or not np.all(a[:, :, 3] == 255):
        raise ValueError("Unexpected altitude or missing coverage")
    for name, x, z, elev in [
        ("Eiger", 405, -3058, 3967),
        ("Jungfrau", -2868, 1457, 4158),
        ("Finsteraarhorn", 9643, 1390, 4274),
    ]:
        i, j = (int(N * (0.5 + v / EXTENT)) for v in (x, z))
        summit = h[j - 20 : j + 21, i - 20 : i + 21].max()
        if abs(int(summit) - elev) > 40:
            raise ValueError(f"{name} has an unexpected peak height of {summit} m")
        print(f"  {name}  {summit} m")
    if a[2032:2064, 2032:2064, :3].mean() < 150:
        raise ValueError("Check centre snowfield registration")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Check the existing terrain and imagery without network access",
    )
    parser.add_argument(
        "--regional",
        action="store_true",
        help="Also match alps.rgba.bin to the inset using the prepared Alps cache",
    )
    args = parser.parse_args()
    if args.verify:
        verify()
        if args.regional:
            verify_regional()
        return
    OUTPUT.mkdir(exist_ok=True)
    for typ in ["rgba", "h16"]:
        a = mosaic(typ == "h16", args.offline)
        path = OUTPUT / f"swiss.{typ}.bin"
        replace(path, a)
        print(f"{path.name}  {a.nbytes} bytes  {sha256(a).hexdigest()}", flush=True)
    verify()
    if args.regional:
        alps.write("rgba", regional_ortho(args.offline))
        verify_regional()


if __name__ == "__main__":
    main()
