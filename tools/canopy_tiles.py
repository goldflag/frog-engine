#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "pillow>=11,<14", "mapbox-vector-tile>=2.2,<3", "scipy>=1.15,<2", "tifffile>=2025.1"]
# ///
"""Bake 2-metre canopy observations into coastal and urban vector pages."""

import argparse
import hashlib
import struct
import zlib

import numpy as np
from city_starter import NEIGHBOURHOODS, selection
from landcover import (
    CACHE,
    OUTPUT,
    download_canopy_band,
    mix32,
    quadkey,
    save,
    worldcover,
)
from scipy import ndimage

PACK = OUTPUT / "canopy-height.bin"
# Fixed z14 survey boundary, independent of which optional tiles are cached.
LIMITS = [
    (923, 7155, 7158),
    (924, 7155, 7158),
    (925, 7155, 7158),
    (926, 7154, 7158),
    (927, 7154, 7158),
    (928, 7153, 7156),
    (929, 7153, 7155),
    (930, 7154, 7154),
    (14972, 9133, 9134),
    (14973, 9131, 9134),
    (14974, 9131, 9134),
    (14975, 9132, 9133),
]
COAST = {(y << 14) | x for x, lo, hi in LIMITS for y in range(lo, hi + 1)}
# Match the starter footprints. Manhattan and chart-specific tree surveys
# have their own high precision data and do not participate here.
URBAN = {
    (y << 14) | x
    for city in ("london", "paris", "tokyo", "milan", "southend", *NEIGHBOURHOODS)
    for z, x, y in selection(city)[0]
    if z == 14
}
PAGES = sorted(COAST | URBAN)


def observations(page, offline):
    """A single native 1024-square block lines up with a vector page."""
    x, y = page & 16383, page >> 14
    key = quadkey(x, y)
    path = CACHE / "surface-cache/canopy-chm-v1" / key / str(y % 32) / f"{x % 32}.bin"
    if not path.is_file() and not offline:
        download_canopy_band(key, y % 32)
    return np.frombuffer(zlib.decompress(path.read_bytes()), "u1").reshape((1024, 1024))


def habitat(page, offline):
    x, y = page & 16383, page >> 14
    at = (np.arange(1024) + 0.5) / 1024
    lon = (x + at) * (360 / 16384) - 180
    lat = np.degrees(np.arctan(np.sinh(np.pi * (1.0 - (y + at) / 8192))))
    return worldcover(lat, lon, CACHE, offline=offline)


def limit(candidates, priorities, available):
    """Select exactly the available count by the stable, unique cell rank."""
    if np.count_nonzero(candidates) > available:
        order = priorities[candidates]
        candidates[candidates] = order < np.partition(order, available)[available]


def select(page, observed, cover):
    wood = (cover == 10) | (cover == 95)
    cells = np.arange(observed.size, dtype="u4").reshape(observed.shape)
    rank = mix32(cells ^ mix32(np.array([page], "u4")))
    if page in URBAN:
        peaks, stand, h = street_trees(observed, cover, wood, rank)
    else:
        peaks, stand, h = coastal_trees(page, observed, cover, wood, rank)
    indices = cells[peaks]
    heights = 4 * np.minimum(h[peaks], 57).astype("u4") + (rank[peaks] & 3)
    spread = np.rint(7.2 * stand[peaks]).clip(0, 7).astype("u4")
    records = (indices | (heights << 20) | (spread << 28)).astype("<u4")
    floor = wood.reshape(256, 4, 256, 4).sum(axis=(1, 3)) >= 8
    return records, np.packbits(floor, bitorder="little")


def street_trees(observed, cover, wood, rank):
    # A 10 m land-cover cell can span roof, street and tree. Demand a
    # resolved local crown even on mapped woodland, never fill gaps with
    # synthetic scrub. The vector worker excludes buildings and paving.
    valid = wood | (cover == 20) | (cover == 30) | (cover == 50)
    h = np.where(valid, observed, 0)
    support = ndimage.uniform_filter((h >= 3).astype("f4"), size=5)
    mature = (support >= 0.22) & (h >= np.where(cover == 50, 5, 4))
    score = np.where(mature, h.astype("u4") * 65536 + (rank >> 16), 0)
    # Narrow garden trees need a smaller neighbourhood than a tall
    # coastal forest. Resolve a second apex only if at least three cells
    # from the first and still entirely supported by the observations.
    primary = mature & (score == ndimage.maximum_filter(score, size=3))
    tail = np.where(~ndimage.maximum_filter(primary, size=5), score, 0)
    secondary = (tail > 0) & (tail == ndimage.maximum_filter(tail, size=3))
    tie = mix32(rank)
    limit(primary, tie, 32768)
    limit(secondary, tie, 32768 - np.count_nonzero(primary))
    stand = ndimage.uniform_filter((h >= 3).astype("f4"), size=9)
    return primary | secondary, stand, h


def coastal_trees(page, observed, cover, wood, rank):
    # Keep a single local maximum on each plateau and recover lower
    # patches in areas with no representative apex. Suppress isolated
    # spikes on steep, sparsely covered slopes.
    # WorldCover also picks up low coastal forest beneath the detection
    # threshold of the height model. Preserve the measured peaks first.
    scrub = cover == 20
    valid = wood | scrub | (cover == 30)
    h = np.where(valid, observed, 0)
    stand = ndimage.uniform_filter((wood | (h >= 3)).astype("f4"), size=9)
    score = np.where((stand >= 0.12) & (h >= 3), h.astype("u4") * 65536 + (rank >> 16), 0)
    primary = (score > 0) & (score == ndimage.maximum_filter(score, size=5))
    # Infill canopy gaps with lower secondary growth. Height below the
    # detection threshold is estimated, including the mangrove margins.
    neighbours = ndimage.uniform_filter(h.astype("f4"), size=31)
    low = np.floor(1.65 + 0.54 * neighbours + ((rank >> 8) & 255) / 255.0).clip(2, 7)
    low = np.where(wood, low, np.where(scrub, 2, 0)).astype("u1")
    h = np.where(h < 3, low, h)
    missing = (h >= 2) & ~ndimage.maximum_filter(primary, size=7)
    residual = np.where(missing, h.astype("u4") * 65536 + (rank >> 16), 0)
    secondary = missing & (residual == ndimage.maximum_filter(residual, size=5))
    # Keep every primary maximum. Thin the lower layer with a separate
    # deterministic rank on pages where a dense canopy fills the pool.
    room = 32768 - np.count_nonzero(primary)
    if room < 0:
        raise ValueError(f"Primary canopy exceeds the vector budget on page {page}")
    tie = mix32(rank)
    limit(secondary, tie, room)
    peaks = primary | secondary
    # Short coastal scrub can be considerably denser than a tall
    # forest. Spend only the remaining slots on this low layer.
    room = 32768 - np.count_nonzero(peaks)
    low = (h >= 2) & (h < 5) & wood & ~ndimage.maximum_filter(peaks, size=5)
    priority = np.where(low, tie, 0)
    low &= priority == ndimage.maximum_filter(priority, size=3)
    limit(low, ~tie, room)
    peaks |= low
    return peaks, stand, h


def bake(offline):
    directory = bytearray()
    payload = bytearray()
    cover = bytearray()
    for key in PAGES:
        peaks, woodland = select(key, observations(key, offline), habitat(key, offline))
        cover.extend(woodland.tobytes())
        payload.extend(peaks.tobytes())
        directory.extend(struct.pack("<II", key, len(payload) // 4))
    data = directory + cover + payload
    header = struct.pack("<4sIII", b"FCH1", len(PAGES), len(payload) // 4, zlib.crc32(data))
    return header + data


def check(raw):
    magic, pages, total, crc = struct.unpack_from("<4sIII", raw)
    if (
        magic != b"FCH1"
        or pages != len(PAGES)
        or total > 4_000_000
        or len(raw) != 16 + 8200 * pages + 4 * total
        or zlib.crc32(raw[16:]) != crc
    ):
        raise ValueError("Bad canopy header or CRC")
    start = 0
    crowns = np.frombuffer(raw, "<u4", offset=16 + 8200 * pages)
    for index, key in enumerate(PAGES):
        page, end = struct.unpack_from("<II", raw, 16 + 8 * index)
        if key != page or not 0 <= end - start <= 32768 or end > total:
            raise ValueError(f"Bad page directory at index {index}")
        records = crowns[start:end]
        cells = records & 0xFFFFF
        height = (records >> 20) & 255
        if (
            np.any(cells[1:] <= cells[:-1])
            or np.any(records >> 31)
            or np.any(height < 8)
            or np.any(height > 231)
        ):
            raise ValueError(f"Bad canopy data on page {page}")
        start = end
    if start != total or total < 100_000:
        raise ValueError("Canopy survey incomplete")
    print(f"{pages} pages, {total:,} peaks, SHA-256 {hashlib.sha256(raw).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Use only cached source bands")
    parser.add_argument(
        "--verify", action="store_true", help="Inspect the pack without downloading"
    )
    args = parser.parse_args()
    raw = PACK.read_bytes() if args.verify else bake(args.offline)
    check(raw)
    if not args.verify:
        save(PACK, raw)


if __name__ == "__main__":
    main()
