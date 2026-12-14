#!/usr/bin/env python3
# /// script
# requires-python = ">=3.12,<3.14"
# dependencies = [
#   "numpy>=2.1,<3", "pillow>=11,<14", "pyshp>=3,<4", "rasterio>=1.4,<2",
#   "scipy>=1.15,<2", "tifffile>=2025.1", "ispc_texcomp==1.0.1",
# ]
# ///
"""Pack 64 selected high-resolution aerial cells into one mipmapped atlas."""

import argparse
import json
import tempfile
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path

import numpy as np
import rasterio
import tifffile
from bay_pack import encode
from bay_surface import CACHE, OUTPUT, TOKEN, atomic_write, bounds, request, sources
from PIL import Image
from rasterio.warp import Resampling, reproject, transform_bounds
from rasterio.windows import Window, from_bounds

CHUNKS = CACHE.parent / "native"
# Each chart cell spans 864 m. A 32-texel skirt sampled from the adjacent
# cells leaves room for anisotropy and mip filtering at a fixed camera pose.
STEP = 864
TEXEL = 0.9
SIDE = 1024
ROWS = {
    -8: [-7, -6, -5],
    -7: [-7, -6, -5],
    -6: [-7, -6, -5, -4],
    -5: [-7, -6, -5, 0, 1],
    -3: [-5, -4, 0, 1, 2],
    -2: range(-5, 4),
    -1: range(-6, 2),
    0: range(-7, 2),
    1: range(-7, 2),
    2: range(-7, 2),
}
CELLS = [(x, y) for y, xs in ROWS.items() for x in xs]
SHEETS = ("13_ne", "13_nw", "13_sw", "13_se")


def lookup():
    index = np.zeros((16, 16), dtype="<u4")
    if len(set(CELLS)) != 64 or len(CELLS) != 64:
        raise ValueError("The observer atlas needs 64 unique cells")
    for i, (x, y) in enumerate(CELLS):
        edges = [(x - 1, y), (x + 1, y), (x, y - 1), (x, y + 1)]
        flags = sum(256 << j for j, key in enumerate(edges) if key not in CELLS)
        index[y + 8, x + 8] = (i + 1) | flags
    return index.tobytes()


def area(x, y):
    return bounds(((x + 0.5) * STEP, (y + 0.5) * STEP, SIDE * TEXEL))


def window(src, cell):
    box = transform_bounds("EPSG:4326", src.crs, *area(*cell))
    rect = from_bounds(*box, transform=src.transform)
    left, top = max(0, int(rect.col_off) - 5), max(0, int(rect.row_off) - 5)
    right = min(src.width, int(rect.col_off + rect.width) + 6)
    bottom = min(src.height, int(rect.row_off + rect.height) + 6)
    if left >= right or top >= bottom:
        return None
    return Window(left, top, right - left, bottom - top)


def regions(path):
    """Only read the COG blocks we sample, merging contiguous ranges."""
    with rasterio.open(path) as src, tifffile.TiffFile(path) as tif:
        page = tif.pages[0]
        w, h = page.tilewidth, page.tilelength
        if src.crs.to_epsg() != 26910 or page.planarconfig != 1 or w != 512 or h != 512:
            raise ValueError(f"Unexpected aerial TIFF layout in {path}")
        width = (src.width + w - 1) // w
        used = set()
        for cell in CELLS:
            rect = window(src, cell)
            if rect is not None:
                for y in range(
                    rect.row_off // h, (rect.row_off + rect.height + h - 1) // h
                ):
                    for x in range(
                        rect.col_off // w, (rect.col_off + rect.width + w - 1) // w
                    ):
                        used.add(y * width + x)
        groups = []
        for block in sorted(used, key=lambda i: page.dataoffsets[i]):
            a = page.dataoffsets[block]
            b = a + page.databytecounts[block]
            if b <= path.stat().st_size:
                continue
            if (
                groups
                and a - groups[-1][1] < 16384
                and b - groups[-1][0] <= 16 * 1024**2
            ):
                groups[-1] = (groups[-1][0], b)
            else:
                groups.append((a, b))
    return groups


def project(paths):
    atlas = np.zeros((8192, 8192, 3), dtype="u1")
    for path in paths:
        with rasterio.open(path) as src:
            for i, cell in enumerate(CELLS):
                rect = window(src, cell)
                if rect is None:
                    continue
                start = np.array([i // 8, i % 8]) * SIDE
                oy, ox = start
                out = atlas[oy : oy + SIDE, ox : ox + SIDE].transpose(2, 0, 1).copy()
                reproject(
                    src.read([1, 2, 3], window=rect),
                    out,
                    src_transform=src.window_transform(rect),
                    src_crs=src.crs,
                    dst_crs="EPSG:4326",
                    resampling=Resampling.cubic,
                    dst_transform=rasterio.transform.from_bounds(
                        *area(*cell), SIDE, SIDE
                    ),
                    init_dest_nodata=False,
                    num_threads=2,
                )
                atlas[oy : oy + SIDE, ox : ox + SIDE] = out.transpose(1, 2, 0)
        print(f"Projected {path.name}", flush=True)
    if (atlas.max(axis=2) == 0).mean() > 0.0001:
        raise ValueError("Incomplete atlas coverage")
    return atlas


def bake(offline):
    CHUNKS.mkdir(exist_ok=True, parents=True)
    # Sparse, expanded GeoTIFFs are for reprojection only. Cache the
    # compressed ranges, then reclaim the staging files on every exit.
    with tempfile.TemporaryDirectory(dir=CHUNKS) as scratch:
        assemble(offline, Path(scratch))


def assemble(offline, scratch):
    images = sources()[0]
    CHUNKS.mkdir(exist_ok=True, parents=True)
    paths = []
    pending = []
    for key in SHEETS:
        url = images[key]
        path = CACHE / Path(url).name
        if not path.is_file():
            raise FileNotFoundError("Run uv run tools/bay_surface.py first")
        groups = regions(path)
        if not groups:
            paths.append(path)
            continue
        target = scratch / path.name
        paths.append(target)
        pending.append((url, path, target, groups))
    needed = [(url, a, b) for url, _, _, groups in pending for a, b in groups]
    print(
        f"{len(needed)} native ranges, {sum(b - a for _, a, b in needed) / 2**20:.1f} MiB",
        flush=True,
    )

    def chunk(url, a, b):
        return CHUNKS / f"{Path(url).stem}-{a}-{b}.bin"

    missing = [q for q in needed if not chunk(*q).is_file()]
    if missing:
        if offline:
            raise FileNotFoundError(f"Missing {len(missing)} native ranges")
        token = json.loads(request(TOKEN))["token"]

        def read(q):
            url, a, b = q
            with atomic_write(chunk(*q)) as stream:
                stream.write(request(url + "?" + token, (a, b)))

        with ThreadPoolExecutor(max_workers=4) as pool:
            for i, _ in enumerate(pool.map(read, missing), 1):
                if i % 12 == 0:
                    print(f"Fetched {i}/{len(missing)} ranges", flush=True)
    digest = sha256()
    for url, path, target, groups in pending:
        with atomic_write(target) as stream:
            stream.write(path.read_bytes())
            for a, b in groups:
                data = chunk(url, a, b).read_bytes()
                if len(data) != b - a:
                    raise ValueError("Truncated aerial tile")
                digest.update(data)
                stream.seek(a)
                stream.write(data)
    if (
        digest.hexdigest()
        != "f84073baf84884d2a80b096c997ceda0342ed3fa0aa6329d963ee95fd092be73"
    ):
        raise ValueError(
            "Native imagery ranges differ from the May 2024 reference mosaic"
        )
    print("Ranges SHA256", digest.hexdigest(), flush=True)
    with rasterio.Env(GDAL_CACHEMAX=64 * 1024**2):
        atlas = project(paths)
    # Verify registration against the independently projected 3 m aerial.
    low = Image.open(OUTPUT / "bay.jpg").convert("L")
    quality = []
    for i, (x, y) in enumerate(CELLS):
        left, top = 4096 + 288 * x, 4096 + 288 * y
        crop = low.crop((left, top, left + 288, top + 288))
        ox, oy = i % 8 * SIDE + 32, i // 8 * SIDE + 32
        tile = Image.fromarray(atlas[oy : oy + 960, ox : ox + 960]).convert("L")
        if np.asarray(crop).std() < 15:
            continue
        a, b = [
            np.array(im.resize((96, 96), Image.Resampling.BOX)).ravel()
            for im in (crop, tile)
        ]
        quality.append(np.corrcoef(a, b)[0, 1])
    print(
        f"{len(quality)} land checks, minimum correlation {min(quality):.4f}",
        flush=True,
    )
    if min(quality) < 0.85:
        raise ValueError("Misaligned aerial atlas")
    encode("detail", Image.fromarray(atlas), header=lookup())


def verify():
    path = OUTPUT / "bay.detail.bin"
    with path.open("rb") as src:
        if (
            path.stat().st_size != 1024 + sum(4**i for i in range(2, 14))
            or src.read(1024) != lookup()
        ):
            raise ValueError("Invalid image atlas length or page table")
    print(f"{path.name} 64 native cells")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    if not args.verify:
        bake(args.offline)
    verify()
