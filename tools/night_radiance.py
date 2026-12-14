#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "rasterio>=1.4,<2"]
# ///
"""Tile 2025 EOG VIIRS nighttime radiance. See night_lighting.md for credits."""

import argparse
import hashlib
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

import numpy as np
import rasterio

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build/planet-base/vnl_v22_2025_average_masked.tif"
OUTPUT = ROOT / "data/night-radiance.bin"
SOURCE = "https://data-geo.baobabtech.app/vnl/v22/2025/average_masked.tif"
SHA256 = "ad443749fe7b6ab851be9800c010c5bb14a5f0c75836b4472c26833aeaaf5fff"
SIDE, PAD, INTERIOR = 512, 16, 480
NX, NY = 180, 90
HEADER = struct.Struct("<4sIIIII")
ENTRY = struct.Struct("<III")
FIRST = HEADER.size + ENTRY.size * NX * NY


def verify_source(path):
    with path.open("rb") as f:
        if hashlib.file_digest(f, "sha256").hexdigest() != SHA256:
            raise ValueError(f"Unexpected VNL V2.2 release or damaged download in {path}")


def fetch(offline):
    if CACHE.exists():
        verify_source(CACHE)
        return
    if offline:
        raise FileNotFoundError(CACHE)
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=CACHE.parent) as scratch:
        tmp = Path(scratch) / CACHE.name
        subprocess.run(
            ["curl", "-fsSL", "--retry", "2", "--max-time", "600", "--max-filesize",
             "366000000", "-o", str(tmp), SOURCE],
            check=True,
        )
        verify_source(tmp)
        tmp.replace(CACHE)


def stripe(src, row):
    # The grid is registered at integer multiples of 1/240 degree. Its
    # first sample is 75 N, 180 W. The last longitude duplicates the first.
    start = row * INTERIOR - PAD - 15 * 240
    first, end = max(0, start), min(start + SIDE, src.height)
    plane = np.zeros((SIDE, 86400), np.uint8)
    if first < end:
        for x in range(0, plane.shape[1], 4800):
            values = src.read(1, window=rasterio.windows.Window(x, first, 4800, end - first))
            if not np.all(np.isfinite(values)):
                raise ValueError("Non-finite radiance")
            # Preserve faint villages without saturating the urban cores.
            encoded = 27.0 * np.log2(1.0 + np.maximum(values, 0.0))
            plane[first-start:end-start, x:x+4800] = np.clip(np.rint(encoded), 0, 255)
    return np.pad(plane, ((0, 0), (PAD, PAD)), mode="wrap")


def write(target):
    index = bytearray()
    with rasterio.open(CACHE) as src, target.open("wb") as f:
        if (src.shape != (33601, 86401) or src.crs.to_epsg() != 4326 or
            not np.allclose(src.xy(0, 0), [-180, 75]) or not np.allclose(src.res, [1/240, 1/240])):
            raise ValueError("Expected the 15 arc-second EOG grid")
        f.seek(FIRST)
        for y in range(NY):
            data = stripe(src, y)
            for x in range(NX):
                page = data[:, x * INTERIOR:x * INTERIOR + SIDE]
                packed = zlib.compress(page.tobytes(), level=5) if page.any() else b""
                index.extend(ENTRY.pack(f.tell(), len(packed), zlib.crc32(packed)))
                f.write(packed)
            if y % 10 == 9:
                print(f"{y+1}/{NY} rows, {f.tell()/1048576:.2f} MiB", flush=True)
        f.seek(0)
        f.write(HEADER.pack(b"FVN1", NX, NY, SIDE, PAD, zlib.crc32(index)))
        f.write(index)


def verify(path):
    with path.open("rb") as f:
        *metadata, checksum = HEADER.unpack(f.read(HEADER.size))
        index = f.read(NX * NY * ENTRY.size)
        if (metadata != [b"FVN1", NX, NY, SIDE, PAD] or
            len(index) != NX * NY * ENTRY.size or zlib.crc32(index) != checksum):
            raise ValueError("Invalid radiance index")
        count = 0
        for i, (offset, size, crc) in enumerate(ENTRY.iter_unpack(index)):
            if offset != f.tell() or size > 270000:
                raise ValueError(f"Bad length in tile {i}")
            payload = f.read(size)
            if len(payload) != size or zlib.crc32(payload) != crc:
                raise ValueError(f"Bad checksum in tile {i}")
            if size and len(zlib.decompress(payload)) != SIDE * SIDE:
                raise ValueError(f"Bad dimensions in tile {i}")
            count += int(size > 0)
        if f.read(1) or count < 2000:
            raise ValueError("Unexpected coverage")
        for name, lat, lon, dark in [
            ("Paris", 48.86, 2.35, False),
            ("Tokyo", 35.68, 139.73, False),
            ("Chicago", 41.88, -87.63, False),
            ("Pacific", -31.15, -140.3, True),
        ]:
            x, col = divmod(round((180 + lon) * 240), INTERIOR)
            y, row = divmod(round((90 - lat) * 240), INTERIOR)
            offset, size, _ = ENTRY.unpack_from(index, (y*NX+x)*ENTRY.size)
            f.seek(offset)
            q = zlib.decompress(f.read(size))[(row+PAD)*SIDE+col+PAD] if size else 0
            if (q > 4 if dark else q < 110):
                raise ValueError(f"Radiance registration failed at {name}")
        print(f"Verified {count:,} lit pages and {NX*NY-count:,} blank pages")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--verify", action="store_true", help="Check the installed pack only")
    args = parser.parse_args()
    if args.verify:
        verify(OUTPUT)
        return
    fetch(args.offline)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as scratch:
        target = Path(scratch) / OUTPUT.name
        write(target)
        verify(target)
        target.replace(OUTPUT)


if __name__ == "__main__":
    main()
