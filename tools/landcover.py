#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "pillow>=11,<14", "mapbox-vector-tile>=2.2,<3", "scipy>=1.15,<2", "tifffile>=2025.1"]
# ///
"""Prepare real roads, land use and individual crowns on the flight charts."""

import argparse
import gzip
import io
import json
import math
import subprocess
import zlib
from itertools import pairwise
from pathlib import Path

import numpy as np
import tifffile
from mapbox_vector_tile import decode
from mapbox_vector_tile.Mapbox import vector_tile_pb2
from PIL import Image
from scipy import ndimage

ROOT = Path(__file__).resolve().parents[1]
OUTPUT = ROOT / "data"
CACHE = ROOT / ".build" / "landcover"
DEG = math.pi * 6371000 / 180
CHARTS = {"bay": (37.793, -122.433), "swiss": (46.55, 8.0), "fuji": (35.361, 138.727)}
CANOPY = "https://dataforgood-fb-data.s3.amazonaws.com/forests/v1/alsgedi_global_v6_float/chm"
COVER = "https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map"
OSM = "https://tiles.openfreemap.org/planet"
SIDE = 24576


def save(path, content):
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".part")
    tmp.write_bytes(content)
    tmp.replace(path)


def fetch(url, file, span=None):
    if not file.is_file():
        cmd = ["curl", "-fsSL", "--retry", "3", "--max-time", "120"]
        if span:
            start, size = span
            cmd += ["-r", f"{start}-{start + size - 1}"]
        print(f"Reading {file.name} from {url}", flush=True)
        data = subprocess.check_output([*cmd, url])
        if span and len(data) != size:
            raise ValueError(f"Invalid byte range from {url}")
        save(file, data)
    return file.read_bytes()


def axes(center, n):
    lat, lon = center
    meters = (np.arange(n) + 0.5 - n / 2) * (SIDE / n)
    return lat - meters / DEG, lon + meters / (DEG * math.cos(math.radians(lat)))


def mercator(lat, lon):
    return (lon / 360 + 0.5) * 16384, (
        0.5 - np.arcsinh(np.tan(np.radians(lat))) / math.tau
    ) * 16384


def ranges(pixel, tile):
    keys = pixel // tile
    for i in np.unique(keys):
        where = np.flatnonzero(keys == i)
        yield int(i), slice(where[0], where[-1] + 1), pixel[where] % tile


def landcover(center, local):
    return worldcover(*axes(center, 4096), local)


def worldcover(lat, lon, local, *, offline=False):
    # ESA WorldCover 2021, 3-degree COGs with deflated 1024 px tiles.
    result = np.zeros((len(lat), len(lon)), np.uint8)
    for west, xs, px in ranges(((lon + 180) * 12000).astype(int), 36000):
        for north, ys, py in ranges(((90 - lat) * 12000).astype(int), 36000):
            w, s = west * 3 - 180, 87 - north * 3
            key = f"{'N' if s >= 0 else 'S'}{abs(s):02d}{'E' if w >= 0 else 'W'}{abs(w):03d}"
            url = f"{COVER}/ESA_WorldCover_10m_2021_v200_{key}_Map.tif"
            path = Path("surface-cache/worldcover-2021") / key
            part = result[ys, xs]
            for x, col, ix in ranges(px, 1024):
                for y, row, iy in ranges(py, 1024):
                    index = y * 36 + x
                    file = path / "0" / f"{index}.bin"
                    if local and (local / file).is_file():
                        data = (local / file).read_bytes()
                    else:
                        if offline:
                            raise FileNotFoundError(CACHE / file)
                        header = fetch(url, CACHE / path / "header.tif", (0, 65536))
                        with tifffile.TiffFile(io.BytesIO(header)) as tif:
                            page = tif.pages[0]
                            if (
                                page.shape != (36000, 36000)
                                or page.tilewidth != 1024
                                or page.predictor != 1
                            ):
                                raise ValueError("Unsupported WorldCover layout")
                            span = page.dataoffsets[index], page.databytecounts[index]
                        data = fetch(url, CACHE / file, span)
                    tile = np.frombuffer(zlib.decompress(data), "u1").reshape(
                        1024, 1024
                    )
                    part[row, col] = tile[iy[:, None], ix]
    if not np.isin(result, [0, 10, 20, 30, 40, 50, 60, 70, 80, 90, 95, 100]).all():
        raise ValueError("Invalid WorldCover data")
    return result


def quadkey(x, y):
    return "".join(str(2 * (y >> i & 1) + (x >> i & 1)) for i in range(13, 4, -1))


def canopy(center, local):
    # CHM at zoom 17. Each 2x2 source neighbourhood contributes its maximum.
    # A compatible local chunk saves a round trip and a full row of TIFF strips.
    x, y = mercator(*axes(center, 8192))
    result = np.zeros((8192, 8192), np.uint8)
    for block_y, row, iy in ranges((y * 1024).astype(int), 1024):
        for block_x, col, ix in ranges((x * 1024).astype(int), 1024):
            key = quadkey(block_x, block_y)
            file = (
                Path("surface-cache/canopy-chm-v1")
                / key
                / str(block_y % 32)
                / f"{block_x % 32}.bin"
            )
            if local and (local / file).is_file():
                raw = (local / file).read_bytes()
            else:
                if not (CACHE / file).is_file():
                    download_canopy_band(key, block_y % 32)
                raw = (CACHE / file).read_bytes()
            tile = np.frombuffer(zlib.decompress(raw), "u1").reshape(1024, 1024)
            result[row, col] = tile[iy[:, None], ix]
    return result


def download_canopy_band(key, band):
    # Read the row offsets from the 64k by 64k source BigTIFF without
    # downloading the complete map. Each compression strip is one row.
    url = f"{CANOPY}/{key}.tif"
    header = fetch(url, CACHE / "chm" / f"{key}.tif", (0, 2 << 20))
    with tifffile.TiffFile(io.BytesIO(header)) as tif:
        page = tif.pages[0]
        if (
            page.shape != (65536, 65536)
            or page.rowsperstrip != 1
            or page.compression not in (8, 32946)
        ):
            raise ValueError("Unsupported canopy source layout")
        offsets, counts, predictor = (
            page.dataoffsets,
            page.databytecounts,
            page.predictor,
        )
    start = band * 2048
    offset = offsets[start]
    last = start + 2047
    data = fetch(
        url,
        CACHE / "chm" / key / f"{band}.bin",
        (offset, offsets[last] + counts[last] - offset),
    )
    raw = np.empty((2048, 65536), np.uint8)
    for row in range(2048):
        i = start + row
        at = offsets[i] - offset
        raw[row] = np.frombuffer(zlib.decompress(data[at : at + counts[i]]), "u1")
    if predictor == 2:
        raw.cumsum(axis=1, dtype=np.uint8, out=raw)
    elif predictor != 1:
        raise ValueError("Unknown CHM predictor")
    pooled = np.maximum(raw[0::2], raw[1::2])
    pooled = np.maximum(pooled[:, 0::2], pooled[:, 1::2])
    for x in range(32):
        file = CACHE / "surface-cache/canopy-chm-v1" / key / str(band) / f"{x}.bin"
        save(file, zlib.compress(pooled[:, 1024 * x : 1024 * (x + 1)].tobytes(), 1))


HALF_WIDTH = {
    "motorway": 6.4,
    "trunk": 6.0,
    "primary": 6.4,
    "secondary": 5.8,
    "tertiary": 5.0,
    "minor": 4.0,
    "service": 2.3,
    "track": 1.6,
    "busway": 2.6,
    "rail": 1.3,
    "transit": 1.1,
}


def roads(center, local):
    lat, lon = center
    dx = 360 * math.cos(math.radians(lat)) * DEG
    x, y = mercator(*axes(center, 8192))
    start_x = (lon / 360 + 0.5) * 16384
    # At most one projection per texel. Keep the wider overlapping stroke,
    # avoiding double-darkened asphalt at intersections and along tile edges.
    atlas = np.zeros((8192, 8192, 2), np.uint8)
    poles = np.zeros((4096, 4096), np.float32)
    template = None
    count = 0
    for tx in range(int(x[0]), int(x[-1]) + 1):
        for ty in range(int(y[0]), int(y[-1]) + 1):
            path = Path("osm-cache/openfreemap/14") / str(tx) / f"{ty}.pbf"
            if local and (local / path).is_file():
                data = (local / path).read_bytes()
            else:
                if not template:
                    template = json.loads(fetch(OSM, CACHE / "osm.json"))["tiles"][0]
                url = template.format(z=14, x=tx, y=ty)
                if not url.startswith("https://tiles.openfreemap.org/"):
                    raise ValueError("Unexpected map tile URL")
                data = fetch(url, CACHE / path)
            if data.startswith(b"\x1f\x8b"):
                data = gzip.decompress(data)
            tile = vector_tile_pb2.tile()
            tile.ParseFromString(data)
            slim = vector_tile_pb2.tile()
            for layer in tile.layers:
                if layer.name == "transportation":
                    slim.layers.add().CopyFrom(layer)
            rows = decode(
                slim.SerializeToString(), default_options={"y_coord_down": True}
            ).get("transportation")
            if not rows:
                continue
            scale = 1 / rows["extent"]
            for feature in rows["features"]:
                attrs = feature["properties"]
                if (
                    attrs.get("brunnel") in ("tunnel", "bridge")
                    or attrs.get("layer", 0) < 0
                ):
                    continue
                width = HALF_WIDTH.get(attrs.get("class"))
                geo = feature["geometry"]
                if not width or geo["type"] not in ("MultiLineString", "LineString"):
                    continue
                lines = geo["coordinates"]
                if geo["type"] == "LineString":
                    lines = [lines]
                for line in lines:
                    paths = []
                    for a, b in line:
                        u = (tx - start_x + a * scale) * dx / 16384
                        v = (
                            lat
                            - math.degrees(
                                math.atan(
                                    math.sinh(
                                        math.tau * (0.5 - (ty + b * scale) / 16384)
                                    )
                                )
                            )
                        ) * DEG
                        paths.append((u / 3 + 4095.5, v / 3 + 4095.5))
                    if width >= 4:
                        place_lights(paths, width, poles)
                    for first, second in pairwise(paths):
                        stroke(atlas, first, second, width)
                        count += 1
    print(
        f"Roads: {count:,} segments, {np.mean(atlas[:, :, 0] >= 128):.2%} coverage",
        flush=True,
    )
    print(f"Street lights: {np.count_nonzero(poles):,} estimated sites")
    # A sharp core at each fixture and a wider pool around its kerb.
    direct = ndimage.gaussian_filter(poles, 0.81) * 3.6
    spill = ndimage.gaussian_filter(poles, 1.9) * 4.8
    lights = np.rint(np.minimum(1, direct + spill) * 255).astype("u1")
    Image.fromarray(lights).save(OUTPUT / "bay.lights.png")
    return atlas


def place_lights(path, width, poles):
    # Follow the polyline across bends, alternating kerbs at regular
    # distances. Geometry is in 3 m pixels. Pole positions are inferred.
    stride = (32 if width >= 5 else 41) / 3
    along = stride * 0.42
    side = 1
    for (x, z), (tx, tz) in pairwise(path):
        dx, dz = tx - x, tz - z
        dist = math.hypot(dx, dz)
        while along < dist:
            offset = (width - 0.6) * side / 3
            col = math.floor((x + 0.5 + (dx * along - dz * offset) / dist) / 2)
            row = math.floor((z + 0.5 + (dz * along + dx * offset) / dist) / 2)
            if 0 <= col < 4096 and 0 <= row < 4096:
                poles[row, col] = max(poles[row, col], min(1, width / 6))
            along += stride
            side = -side
        along -= dist


def stroke(atlas, a, b, width):
    # Analytic capsule, storing signed distance to kerb and road half-width
    # in 10 cm steps. The zero value is outside the interpolation footprint.
    x, z = a
    dx, dz = b[0] - x, b[1] - z
    d2 = dx * dx + dz * dz
    if d2 < 1.0e-6:
        return
    margin = 6
    l = max(0, int(min(x, b[0])) - margin)
    r = min(8192, int(max(x, b[0])) + margin + 1)
    t = max(0, int(min(z, b[1])) - margin)
    e = min(8192, int(max(z, b[1])) + margin + 1)
    if r <= l or e <= t:
        return
    px = np.arange(l, r) - x
    pz = (np.arange(t, e) - z)[:, None]
    along = np.clip((px * dx + pz * dz) / d2, 0, 1)
    dist = width - 3 * np.sqrt((px - along * dx) ** 2 + (pz - along * dz) ** 2)
    sub = atlas[t:e, l:r]
    score = np.rint(128 + dist * 10)
    replace = score > sub[:, :, 0]
    sub[:, :, 0][replace] = score[replace]
    sub[:, :, 1][replace] = round(width * 10)


def mix32(word):
    word = (word ^ (word >> 16)) * np.uint32(0x7FEB352D)
    word = (word ^ (word >> 15)) * np.uint32(0x846CA68B)
    return word ^ (word >> 16)


def crowns(chart, cover, height, network=None):
    # Local maxima in the metre-scale canopy, with a fixed integer priority
    # to break plateaus. A continental seed changes neither tile ownership
    # nor species when a camera returns to the same patch.
    result = []
    for top in range(0, 8192, 512):
        # Five halo cells cover the primary maximum and both passes
        # over unrepresented forest, including adjacent strip edges.
        y0, y1 = max(0, top - 5), min(8192, top + 517)
        gy, gx = np.ogrid[y0:y1, :8192]
        rank = (gy.astype("u4") * 8192 + gx.astype("u4")) ^ np.uint32(0x84F926C1)
        rank = mix32(rank)
        h = height[y0:y1]
        cls = cover[gy // 2, gx // 2]
        score = h.astype("u4") * 65536 + (rank >> 16)
        nearby = ndimage.maximum_filter(score, size=3)
        # Include smaller, lower-canopy trees in real forests. Exclude
        # cultivated rows, snow and water, and trim windblown road overhangs.
        keep = (score == nearby) & ((h >= 5) | ((h >= 3) & (cls == 10)))
        keep &= (
            (cls != 70)
            & (cls != 80)
            & (cls != 40)
            & (cls != 60)
        )
        if network is not None:
            keep &= network[y0:y1, :, 0] < 122
        # Keep a second peak only inside a measured, closed forest
        # where no primary peak lies within two cells. This recovers
        # growth on slopes and the low shoulders of taller crowns.
        density = ndimage.uniform_filter((h >= 5).astype("f4"), size=5)
        gaps = (cls == 10) & (h >= 6) & (density >= 0.64)
        gaps &= ~ndimage.maximum_filter(keep, size=5)
        if network is not None:
            gaps &= network[y0:y1, :, 0] < 122
        residual = np.where(gaps, score, 0)
        keep |= gaps & (score == ndimage.maximum_filter(residual, size=5))
        keep &= (gy >= top) & (gy < top + 512)
        y, x = np.nonzero(keep)
        seed = rank[y, x]
        density = density[y, x]
        h = h[y, x].astype("u4")
        spread = np.rint(8.0 * density - 0.6 - 0.16 * np.maximum(0.0, h - 17.0)).clip(0, 7)
        # Subcell jitter decorrelates grid rows while preserving the source
        # cell of each peak. Coordinates are in 3/8 m steps from the NW edge.
        ax = x.astype("u4") * 8 + ((seed >> 27) % 6 + 1)
        az = (y + y0).astype("u4") * 8 + ((seed >> 21) % 6 + 1)
        size = np.minimum(h, 57) * 4 + (seed % 4)
        # The selected rank is biased high on every height plateau.
        # Rehash before assigning species, otherwise broadleaves replace
        # most of a conifer stand. Nearby trees share some propensity.
        key = mix32(seed ^ np.uint32(0x54A79F1B))
        patch = ((y + y0) // 8 * 1024 + x // 8).astype("u4")
        grove = (mix32(patch ^ np.uint32(0x91523DC9)) >> 24).astype("i4") - 128
        threshold = {"bay": 27, "swiss": 199, "fuji": 148}[chart]
        if chart == "bay":
            # The western parks have far more cypress and pine than most
            # city blocks. Taper the grove prior toward their boundaries.
            east = ax.astype("f4") * .375 - 12288.0
            south = az.astype("f4") * .375 - 12288.0
            gg = np.maximum(np.abs(east + 4410) - 2300,
                            np.abs(south - 2494 + .045 * (east + 4410)) - 418)
            presidio = np.hypot(east + 2960, (south + 495) * 1.22) - 1390
            parks = np.maximum(np.clip(.72 - gg / 168., 0., 1.),
                               np.clip(.68 - presidio / 370., 0., 1.))
            threshold = np.rint(27 + 78 * parks).astype("i4")
        chance = threshold + grove * np.minimum(threshold, 256 - threshold) // 128
        conifer = (key & 255) < chance
        style = (key & 0xFFFF1E00) | (spread.astype("u4") << 13) | (conifer.astype("u4") << 8) | size
        result.append(np.stack([ax | (az << 16), style], axis=1))
    trees = np.concatenate(result)
    # Nearby draws and whole-cluster rejection both use this 192 m grid.
    key = ((trees[:, 0] >> 9) & 127) + ((trees[:, 0] >> 25) << 7)
    trees = trees[np.argsort(key, kind="stable")]
    print(f"{chart}: {len(trees):,} crowns", flush=True)
    save(OUTPUT / f"{chart}.trees.bin", trees.astype("<u4").tobytes())


def process(chart, work):
    h = np.fromfile(work / "canopy.bin", "u1").reshape(8192, 8192)
    cover = np.fromfile(work / "cover.bin", "u1").reshape(4096, 4096)
    network = None
    if chart == "bay":
        network = np.asarray(Image.open(OUTPUT / "bay.roads.png"))
        # Two bands of local, independent vegetation evidence. The first
        # informs material choice, the second softens contact under trees.
        canopy = h.reshape(4096, 2, 4096, 2).mean(axis=(1, 3), dtype=np.float32)
        canopy = ndimage.gaussian_filter(np.minimum(canopy * 19, 255), sigma=0.72)
        atlas = np.stack([cover, canopy.astype("u1")], axis=2)
        Image.fromarray(atlas).save(OUTPUT / "bay.cover.png")
    crowns(chart, cover, h, network)


def verify(chart):
    path = OUTPUT / f"{chart}.trees.bin"
    if path.stat().st_size % 8 or not 0 < path.stat().st_size <= 5_000_000 * 8:
        raise ValueError(f"Invalid crown record count in {path}")
    position, traits = np.memmap(path, mode="r", dtype="<u4").reshape(-1, 2).T
    x, z = position & 65535, position >> 16
    cells = (x >> 9) + ((z >> 9) << 7)
    if np.any(cells[1:] < cells[:-1]):
        raise ValueError("Crowns are not in 192 m cell order")
    if np.any((traits & 255) < 12) or np.any((traits & 255) > 231):
        raise ValueError("Out-of-range canopy height")
    # Every 3 m cell can yield at most one local maximum, even where
    # adjacent 512-row extraction strips overlap.
    source = (x >> 3) + ((z >> 3) << 13)
    if len(np.unique(source)) != len(source) or np.any(
        (x % 8 == 0) | (x % 8 == 7) | (z % 8 == 0) | (z % 8 == 7)
    ):
        raise ValueError("A canopy cell was duplicated or misplaced")
    if chart == "bay":
        with Image.open(OUTPUT / "bay.lights.png") as lights:
            if (
                lights.size != (4096, 4096)
                or lights.mode != "L"
                or lights.getextrema() != (0, 255)
            ):
                raise ValueError("Invalid light coverage")
        with Image.open(OUTPUT / "bay.roads.png") as im:
            if im.size != (8192, 8192) or im.mode != "LA":
                raise ValueError("Invalid road atlas")
            road = np.asarray(im)[:, :, 0]
            if np.any(road[z >> 3, x >> 3] >= 122):
                raise ValueError("Tree on a road")
            if np.count_nonzero(road >= 128) < 1000000:
                raise ValueError("Missing road coverage")
    print(
        f"Verified {chart}: {len(position):,} crowns in {len(np.unique(cells)):,} groups"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--cache", type=Path, help="Optional read-only flight-sim data folder"
    )
    parser.add_argument("--chart", choices=CHARTS, default="bay")
    parser.add_argument("--roads-only", action="store_true")
    parser.add_argument(
        "--repack", action="store_true", help="Reuse previous canopy and land cover"
    )
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Check the generated chart without fetching data",
    )
    args = parser.parse_args()
    chart = args.chart
    center = CHARTS[chart]
    work = CACHE / chart
    if args.verify:
        return verify(chart)
    OUTPUT.mkdir(exist_ok=True)
    work.mkdir(parents=True, exist_ok=True)
    if args.repack:
        process(chart, work)
        return verify(chart)
    if chart == "bay":
        road_path = OUTPUT / "bay.roads.png"
        if (
            not road_path.exists()
            or not (OUTPUT / "bay.lights.png").exists()
            or args.roads_only
        ):
            network = roads(center, args.cache)
            Image.fromarray(network).save(road_path, compress_level=4)
        if args.roads_only:
            return
    cover = landcover(center, args.cache)
    print(
        f"{chart} forest {np.mean(cover == 10):.2%}, built {np.mean(cover == 50):.2%}",
        flush=True,
    )
    save(work / "cover.bin", cover.tobytes())
    chm = canopy(center, args.cache)
    print(f"Canopy: {np.mean(chm >= 4):.2%} tall, max {chm.max()} m", flush=True)
    save(work / "canopy.bin", chm.tobytes())
    process(chart, work)
    verify(chart)


if __name__ == "__main__":
    main()
