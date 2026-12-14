#!/usr/bin/env python3
# /// script
# requires-python = ">=3.12,<3.14"
# dependencies = [
#   "numpy>=2.1,<3", "pillow>=11,<14", "pyshp>=3,<4", "rasterio>=1.4,<2",
#   "scipy>=1.14,<2", "tifffile>=2025.1",
# ]
# ///
"""Bake the San Francisco Bay insets in the engine's north-up spherical chart."""

import argparse
import json
import logging
import math
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from hashlib import file_digest, sha256
from io import BytesIO
from pathlib import Path

import numpy as np
import rasterio
import shapefile
import tifffile
from alps import EARTH, OUTPUT, ROOT
from PIL import Image
from rasterio.features import rasterize
from rasterio.transform import from_bounds
from rasterio.warp import Resampling, reproject
from scipy import ndimage

CACHE = ROOT / ".build" / "bay-surface" / "sources"
LAT, LON = 37.793, -122.433
SPAN = 24576
MAIN, CITY = (0, 0, SPAN), (3000, 300, 4096)
SIZE = 4096
NAIP = "https://naipeuwest.blob.core.windows.net/naip/v002/ca/2024/ca_060cm_2024/37122"
TOKEN = "https://planetarycomputer.microsoft.com/api/sas/v1/token/naipeuwest/naip"
TNM = "https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/1m/Projects"
WATER = "https://www2.census.gov/geo/tiger/TIGER2025/AREAWATER"
FALLBACK = (
    "https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/"
    "historical/n38w123/USGS_13_n38w123_20250826.tif"
)
DOWNTOWN = "13_se"
SOURCE_DIGEST = "1690243789f53dc57e91f61c87fb3b3891b01aa2e1ac3398e45684aad84a8be5"

# Revisions from the NAIP STAC collection and The National Map products API.
IMAGES = {
    "29": "13_nw 13_sw 12_ne 12_se 04_se 05_sw 20_ne 21_sw 21_nw",
    "20": "13_se 14_sw 13_ne 04_sw 05_se 06_sw 06_se 12_nw 14_nw 14_se 14_ne 21_se 21_ne 22_nw 22_ne 22_sw",
}
DEM = {
    "CA_NoCAL_Wildfires_B5b_2018": "54y418 54y419 55y419 55y420 56y419 56y420",
    "CA_NoCal_Wildfires_B5b_QL1_2018": "53y419 53y420 54y419 54y420 55y419 55y420",
    "CA_NoCAL_3DEP_Supp_Funding_2018_D18": "55y420",
    "CA_AlamedaCounty_2021_B21": "55y419 55y420 56y418 56y419 56y420",
    "CA_CaliforniaGaps_B23": "54y418 55y418",
    "CA_SanFrancisco_B23": "54y418 54y419 55y418 55y419",
}
COUNTIES = ("001", "013", "041", "075", "081")


def sources():
    images = {}
    for day, tiles in IMAGES.items():
        for tile in tiles.split():
            images[tile] = f"{NAIP}/m_37122{tile}_10_060_202405{day}.tif"
    dem = []
    for project, tiles in DEM.items():
        prefix = "1m" if project.endswith("2018") else "1M_10"
        for tile in tiles.split():
            dem.append(f"{TNM}/{project}/TIFF/USGS_{prefix}_x{tile}_{project}.tif")
    water = [f"{WATER}/tl_2025_06{county}_areawater.zip" for county in COUNTIES]
    return images, [FALLBACK, *dem], water


def request(url, span=None):
    # Do not write temporary signatures to logs.
    cmd = ["curl", "-fsSL", "--max-time", "120", "--retry", "3"]
    if span:
        start, end = span
        cmd += ["--range", f"{start}-{end - 1}"]
    reply = subprocess.run(cmd + [url], check=False, capture_output=True)
    if reply.returncode or (span and len(reply.stdout) != end - start):
        raise RuntimeError(f"Download failed for {url.split('?')[0]}, range {span}")
    return reply.stdout


@contextmanager
def atomic_write(path):
    with tempfile.TemporaryDirectory(dir=path.parent) as staging:
        temp_path = Path(staging) / path.name
        with temp_path.open("wb") as stream:
            yield stream
        temp_path.replace(path)


def fetch(url, offline, token):
    path = CACHE / Path(url).name
    if path.is_file():
        return path
    if offline:
        raise FileNotFoundError(f"Missing cached source {path}")
    with atomic_write(path) as tmp:
        # This one 2018 sheet has its TIFF directory at the end of the file.
        if url.endswith((".zip", "x55y420_CA_NoCal_Wildfires_B5b_QL1_2018.tif")):
            tmp.write(request(url))
        else:
            if url.startswith(NAIP):
                url += "?" + token
            # Other cloud-optimised TIFFs store the overview pyramid first.
            # Fetch to the end of the 4x level except in the city inset.
            head = request(url, (0, 65536))
            with tifffile.TiffFile(BytesIO(head)) as tif:
                level = 0 if f"37122{DOWNTOWN}_" in path.name else 2
                page = tif.pages[level]
                end = max(a + b for a, b in zip(page.dataoffsets, page.databytecounts))
                if level and end > min(tif.pages[level - 1].dataoffsets):
                    raise ValueError(f"Unexpected TIFF layout for {path.name}")
            tmp.write(head)
            start = len(head)
            while start < end:
                stop = min(start + 16 * 1024**2, end)
                tmp.write(request(url, (start, stop)))
                start = stop
    print(f"{path.name}  {path.stat().st_size / 1e6:.1f} MB", flush=True)
    return path


def prepare(offline=False):
    CACHE.mkdir(parents=True, exist_ok=True)
    # Some older lidar sheets set GDAL_NODATA to the float32 limit as text.
    # Only byte offsets matter here. Rasterio reads the actual mask later.
    logging.getLogger("tifffile").setLevel(logging.ERROR)
    images, dem, water = sources()
    token = ""
    if not offline and any(
        not (CACHE / Path(url).name).exists() for url in images.values()
    ):
        token = json.loads(request(TOKEN))["token"]
    with ThreadPoolExecutor(max_workers=4) as pool:
        files = [
            pool.submit(fetch, url, offline, token)
            for url in [*images.values(), *water, *reversed(dem)]
        ]
        paths = [result.result() for result in files]
    digest = sha256()
    for path in sorted(paths, key=lambda p: p.name):
        digest.update(path.name.encode("ascii"))
        with path.open("rb") as stream:
            digest.update(file_digest(stream, "sha256").digest())
    if digest.hexdigest() != SOURCE_DIGEST:
        raise ValueError(
            f"Source digest mismatch for {CACHE}. Check for damaged or republished sheets."
        )


def bounds(frame):
    x, z, width = frame
    sy = math.degrees(1 / EARTH)
    sx = sy / math.cos(math.radians(LAT))
    return (
        LON + sx * (x - width / 2),
        LAT - sy * (z + width / 2),
        LON + sx * (x + width / 2),
        LAT - sy * (z - width / 2),
    )


def mosaic(paths, frame, size, *, height=False, full=False):
    bands = 1 if height else (3 if full else 4)
    fill = -9999 if height else 0
    out = np.full((bands, size, size), fill, dtype=np.float32 if height else np.uint8)
    transform = from_bounds(*bounds(frame), size, size)
    for path in paths:
        level = {} if full else {"overview_level": 1}
        with rasterio.open(path, **level) as src:
            if src.crs.to_epsg() != (
                4269 if path.name == Path(FALLBACK).name else 26910
            ):
                raise ValueError(f"Unexpected reference system for {path}")
            data = src.read(list(range(1, bands + 1)))
            if height:
                data[data < -500] = fill
            # Keep valid pixels from earlier tiles in the gaps of partial surveys.
            reproject(
                source=data,
                destination=out,
                src_transform=src.transform,
                src_crs=src.crs,
                src_nodata=fill if height else None,
                dst_transform=transform,
                dst_crs="EPSG:4326",
                dst_nodata=fill if height else None,
                init_dest_nodata=False,
                resampling=Resampling.cubic if not height else Resampling.bilinear,
                num_threads=2,
            )
    return out


def water_areas(paths):
    polygons = []
    for path in paths:
        with shapefile.Reader(str(path)) as reader:
            for feature in reader.iterShapeRecords(bbox=bounds(MAIN)):
                sea = feature.record.MTFCC in {"H2051", "H2053"}
                polygons.append((feature.shape.__geo_interface__, 2 if sea else 1))
    n = SIZE * 2
    return rasterize(
        polygons,
        out_shape=(n, n),
        transform=from_bounds(*bounds(MAIN), n, n),
        dtype=np.uint8,
    )


def shoreline(heights, water, aerial):
    """Refine the vector shore at 3 m before reducing to the 6 m relief grid."""
    land = heights.copy()
    sea = water == 2
    margin = ndimage.maximum_filter(sea, size=9)
    # Restrict image classification to the vicinity of mapped tidal water.
    # This keeps shadows and blue roofs out, while retaining piers the lidar
    # omitted along with the bridges.
    for row in range(0, 2 * SIZE, 512):
        rows = slice(row, row + 512)
        alt = land[row // 2 : row // 2 + 256].repeat(2, axis=0).repeat(2, axis=1)
        g = aerial[1, rows].astype(np.float32)
        nir = aerial[3, rows].astype(np.float32)
        sea[rows] |= margin[rows] & (alt < 0.5) & (g > 1.65 * nir)
        sea[rows] &= ~((alt > 3.5) | ((alt > 1.5) & (g < 1.3 * nir)))
    del margin
    # TIGER includes roofed reservoirs. Accept an inland body only with
    # significant open water in the green and near-infrared bands (NDWI).
    regions, _ = ndimage.label(water[::2, ::2] == 1)
    for label, box in enumerate(ndimage.find_objects(regions), 1):
        mask = regions[box] == label
        rows, cols = (slice(2 * s.start, 2 * s.stop) for s in box)
        fine = water[rows, cols] == 1
        g = aerial[1, rows, cols].astype(np.float32)
        nir = aerial[3, rows, cols].astype(np.float32)
        sample = mask.repeat(2, axis=0).repeat(2, axis=1) & fine
        if (g[sample] > 1.3 * nir[sample]).mean() < 0.35 or np.median(
            nir[sample]
        ) > 112:
            continue
        level = np.median(heights[box][mask])
        surface = mask & (np.abs(heights[box] - level) < 1.0)
        land[box][surface] = max(0.0, level)
        sea[rows, cols] |= surface.repeat(2, axis=0).repeat(2, axis=1) & fine
    ocean = sea & (water != 1)
    offshore = ocean.reshape(SIZE, 2, SIZE, 2).sum(axis=(1, 3), dtype=np.uint8)
    land[offshore >= 2] = 0
    land[offshore < 2] = np.maximum(0.3, land[offshore < 2])
    mask = np.asarray(
        Image.fromarray(sea.view(np.uint8) * 255).resize(
            (SIZE, SIZE), Image.Resampling.BOX
        )
    )
    return np.rint(land * 10).astype("<u2"), mask


def write(path, data):
    with atomic_write(path) as tmp:
        if path.suffix == ".jpg":
            Image.fromarray(data.transpose(1, 2, 0)).save(
                tmp, "JPEG", quality=94, subsampling=0
            )
        else:
            data.tofile(tmp)
    with path.open("rb") as stream:
        digest = file_digest(stream, "sha256").hexdigest()
    print(f"{path.name}  {path.stat().st_size} bytes  {digest}", flush=True)


def bake(offline):
    prepare(offline)
    images, dem, water = sources()

    def local(urls):
        return [CACHE / Path(url).name for url in urls]

    OUTPUT.mkdir(parents=True, exist_ok=True)
    print("Projecting bare-earth lidar and aerial overviews...", flush=True)
    heights = mosaic(local(dem), MAIN, SIZE, height=True)[0]
    aerial = mosaic(local(images.values()), MAIN, 2 * SIZE)
    shore = water_areas(local(water))
    if (heights[shore[::2, ::2] == 0] < -50).any():
        raise ValueError("Missing land elevation")
    terrain, mask = shoreline(heights, shore, aerial)
    # Unflown corners are over open ocean. Avoid black albedo at distant mips.
    absent = aerial.max(axis=0) == 0
    aerial[:3, absent] = np.array([[55], [95], [98]], dtype=np.uint8)
    write(OUTPUT / "bay.h16.bin", terrain)
    write(OUTPUT / "bay.water.bin", mask)
    write(OUTPUT / "bay.jpg", aerial[:3])
    del heights, shore, aerial, terrain, mask, absent
    print("Projecting full-resolution downtown imagery...", flush=True)
    city = mosaic(local([images[DOWNTOWN]]), CITY, 2 * SIZE, full=True)
    write(OUTPUT / "downtown.jpg", city)


def verify():
    def grid(name, dtype):
        path = OUTPUT / name
        if path.stat().st_size != SIZE * SIZE * np.dtype(dtype).itemsize:
            raise ValueError(f"Unexpected grid size for {path}")
        return np.memmap(path, dtype=dtype, mode="r", shape=(SIZE, SIZE))

    relief = grid("bay.h16.bin", "<u2")
    mask = grid("bay.water.bin", "u1")
    coverage = mask.mean() / 255
    if not 0.58 < coverage < 0.61 or not 3900 < relief.max() < 4100:
        raise ValueError("Unexpected water coverage or elevation range")
    print(f"Water coverage {coverage:.2%}")
    for place, x, z, wet, lo, hi in (
        ("Golden Gate", -4000, -2900, 255, 0, 0),
        ("Bay Bridge", 4789, -817, 255, 0, 0),
        ("Alcatraz", 879, -3692, 0, 28, 35),
        ("Telegraph Hill", 2390, -1045, 0, 87, 93),
        ("Twin Peaks", -1292, 4609, 0, 274, 284),
        ("Financial District", 3190, 334, 0, 2, 8),
        ("Lake Merced", -5192, 8318, 255, 5, 6),
        ("Golden Gate Park", -3789, 2578, 255, 86, 88),
        ("Sunset Reservoir roof", -4443, 4772, 0, 119, 125),
        ("Brooks Island", 6810, -11556, 0, 40, 50),
    ):
        i, j = (int(SIZE * (0.5 + v / SPAN)) for v in (x, z))
        h = int(relief[j, i]) / 10
        if not lo <= h <= hi or mask[j, i] != wet:
            raise ValueError(f"Unexpected height or coverage for {place}")
        print(f"  {place}  {h:.1f} m")
    # The same 1200 m block spans 400 pixels in the base and 2400 downtown.
    # Compare brightness at matching ground locations to catch small offsets.
    patches = []
    for name, cx, cz, width in (
        ("bay.jpg", 5096, 4196, 400),
        ("downtown.jpg", 4096, 4096, 2400),
    ):
        with Image.open(OUTPUT / name) as img:
            if img.size != (8192, 8192) or img.mode != "RGB":
                raise ValueError(f"Unexpected size or bands for {name}")
            r = width // 2
            patch = img.crop((cx - r, cz - r, cx + r, cz + r)).convert("L")
            patches.append(
                np.asarray(patch.resize((400, 400), Image.Resampling.BOX)).ravel()
            )
    corr = np.corrcoef(*patches)[0, 1]
    if not corr > 0.98:
        raise ValueError(f"Downtown alignment failed with correlation {corr:.4f}")
    print(f"Downtown brightness correlation {corr:.4f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--offline", action="store_true", help="Use only cached source data"
    )
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Check existing outputs without downloading or rebuilding",
    )
    args = parser.parse_args()
    if not args.verify:
        # One pass over each sheet, so retaining decoded blocks wastes RAM.
        with rasterio.Env(GDAL_CACHEMAX=64 * 1024**2):
            bake(args.offline)
    verify()


if __name__ == "__main__":
    main()
