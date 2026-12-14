#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "rasterio>=1.4,<2", "pillow>=11,<14", "scipy>=1.15,<2"]
# ///
"""Estimate light paths and beach relief for two tropical sand banks.

The negative values are optical depths scaled into metres for rendering.
They do not represent soundings. See shallow_banks.md.
"""

import argparse
import hashlib
import subprocess
import tempfile
from dataclasses import dataclass
from pathlib import Path

import coastal_reflectance as surface
import coastal_relief as relief
import numpy as np
import rasterio as rio
from rasterio.warp import Resampling, reproject
from scipy.ndimage import distance_transform_edt, gaussian_filter, median_filter

CACHE = relief.ROOT / ".build" / "shallows"
PACK = relief.ROOT / "data" / "shallow-banks.bin"


@dataclass(frozen=True)
class Island:
    name: str
    epsg: int
    west: int
    north: int
    window: tuple
    scenes: tuple
    models: tuple
    attenuation: float
    tidal_scenes: tuple = ()

    @property
    def origin(self):
        return rio.Affine(10, 0, self.west, 0, -10, self.north)

    @property
    def shape(self):
        return self.window[3], self.window[2]


ISLANDS = (
    Island(
        "hill",
        32755,
        705080,
        7764200,
        (512, 3584, 1536, 1024),
        (
            "S2B_55KGT_20250703_0_L2A",
            "S2C_55KGT_20250817_0_L2A",
            "S2A_55KGT_20250829_0_L2A",
        ),
        ("S21_00_E149", "S21_00_E148"),
        0.47,
        (
            "S2B_55KGT_20250613_0_L2A",
            "S2B_55KGT_20250921_0_L2A",
            "S2A_55KGT_20251008_1_L2A",
        ),
    ),
    Island(
        "exuma",
        32618,
        340960,
        2684640,
        (4096, 1536, 2560, 2048),
        (
            "S2C_18QUM_20250428_0_L2A",
            "S2C_18QUM_20250528_0_L2A",
            "S2B_18QUM_20251229_0_L2A",
        ),
        ("N24_00_W077",),
        0.236,
    ),
)


def elevation(island, hashes, offline):
    dem = np.full(island.shape, -9999.0, dtype="f4")
    for tile in island.models:
        key = f"Copernicus_DSM_COG_10_{tile}_00_DEM"
        dest = CACHE / f"{key}.tif"

        def valid(p, digest=hashes[dest.name]):
            return p.is_file() and hashlib.sha256(p.read_bytes()).hexdigest() == digest

        if not valid(dest):
            if offline:
                raise ValueError(f"Missing or invalid surface model {dest.name}")
            with tempfile.TemporaryDirectory(dir=CACHE) as tmp:
                path = Path(tmp) / dest.name
                url = f"https://copernicus-dem-30m.s3.amazonaws.com/{key}/{dest.name}"
                subprocess.run(
                    [
                        "curl",
                        "--silent",
                        "--show-error",
                        "--fail",
                        "--location",
                        "--max-time",
                        "90",
                        "--max-filesize",
                        "60000000",
                        "--retry",
                        "2",
                        "-o",
                        str(path),
                        url,
                    ],
                    check=True,
                )
                if not valid(path):
                    raise ValueError(f"Unexpected surface model revision {url}")
                path.replace(dest)
        with rio.open(dest) as src:
            reproject(
                rio.band(src, 1),
                dem,
                dst_transform=island.origin,
                dst_crs=island.epsg,
                dst_nodata=-9999.0,
                resampling=Resampling.bilinear,
                init_dest_nodata=False,
            )
    if not np.isfinite(dem).all() or dem.min() < -100.0:
        raise ValueError(f"Incomplete coverage over {island.name}")
    return np.maximum(dem, 0.0)


def reflectance(island, hashes, offline):
    frames = []
    for scene in island.scenes + island.tidal_scenes:
        bands = [
            surface.observe(
                scene,
                c,
                hashes,
                offline,
                cache_dir=CACHE / island.name,
                bounds=island.window,
                crs=island.epsg,
                transform=island.origin,
            )
            for c in ("red", "green", "blue", "nir")
        ]
        a = np.stack(bands, axis=2).astype("f4") * 0.0001
        # A common dark target across passes reduces residual veiling
        # from haze and view-dependent glint over open water.
        floor = np.percentile(a, 0.6, axis=(0, 1)).astype("f4")
        frames.append(a - floor)
    observed = np.median(np.stack(frames[:3]), axis=0, overwrite_input=True)
    if not island.tidal_scenes:
        return observed, None
    # The clearest days over Hill Inlet all exposed the same wide bars.
    # Additional passes show more of the bank submerged. Require a blue
    # excess and low infrared on at least two of those passes. This avoids
    # painting cloud, sunglint or a shadow into dry land as a channel.
    tides = np.stack(frames[3:])
    r, g, b, nir = tides.transpose(3, 0, 1, 2)
    water = (np.minimum(g, b) - r > 0.014) & (nir < 0.061)
    wet = (np.count_nonzero(water, axis=0) >= 2) & (observed[:, :, 1] > 0.044)
    flooded = np.median(tides, axis=0, overwrite_input=True)
    mask = gaussian_filter(wet.astype("f4"), 0.61)
    # Intertidal sand is visible on the dry days and covered on wet
    # days. Its red return under water separates a narrow exposed
    # crest from the deeper flanks. Retain the dry sand albedo even
    # where the virtual waterline is just above it.
    mobile = mask * np.clip((observed[:, :, 3] - 0.034) * 6.9, 0.0, 1.0)
    ridge = gaussian_filter(flooded[:, :, 0], 1.24)
    level = np.clip(1.73 * np.log(np.maximum(ridge, 0.01) / 0.087), -2.55, 1.54)
    return observed + mask[:, :, None] * (flooded - observed), (mobile, level, observed)


def model(island, dem, scene):
    observed, tide = scene
    r, g, b, nir = observed.transpose(2, 0, 1)
    # Beach sand remains bright in the infrared. Submerged bars lose
    # that signal even when they look almost white in visible light.
    vegetation = (nir > 0.047) & (nir > 1.35 * r)
    exposed = (nir > 0.101) & (r > 0.126) & (g > 0.092)
    dry = vegetation | exposed | (dem > 10.0)
    dry = median_filter(dry, size=3)
    inland = distance_transform_edt(dry).astype("f4")
    offshore = distance_transform_edt(~dry).astype("f4")

    # Limit the canopy bias near the strand. Keep the surveyed interior
    # relief while interpolating a beach profile below the first trees.
    shoulder = gaussian_filter(vegetation.astype("f4"), 1.23)
    top = np.maximum(
        0.16, np.minimum(inland * (0.48 + 3.71 * shoulder), dem - 3.7 * shoulder)
    )
    top = np.maximum(top, np.minimum(2.25, 0.46 * inland))
    top = np.where(exposed & (dem < 6.0), np.minimum(top, 0.29 * inland + 0.21), top)

    # The green channel has appreciable range over light sand. Red
    # returns become unreliable at depth, but resolve intertidal banks.
    # The coefficients are aesthetic approximations for each water type.
    green = np.maximum(0.0001, g - 0.002 - 0.31 * np.clip(nir, 0, 0.018))
    red = np.maximum(0.0001, r - 0.003 - 0.18 * np.clip(nir, 0, 0.022))
    long_path = -np.log(np.clip(green / 0.36, 0.0009, 1.0)) / island.attenuation
    short_path = -np.log(np.clip(red / 0.286, 0.0009, 1.0)) / (
        island.attenuation + 0.55
    )
    shoal = np.clip((red - 0.004) * 25.0, 0.0, 1.0)
    depth = long_path + 0.69 * shoal * (short_path - long_path)
    depth += 24.0 * np.clip(1.0 - green / 0.022, 0.0, 1.0) ** 2
    depth = np.clip(depth, 0.26, offshore * (0.63 + 1.98 * shoulder) + 0.24)
    height = gaussian_filter(np.where(dry, top, -depth), 0.62).astype("f4")

    if tide is not None:
        mobile, level, bare = tide
        height += mobile * (level - height)
        bare_weight = mobile * np.clip((height + 0.27) * 3.9, 0.0, 1.0)
        measured = observed + bare_weight[:, :, None] * (bare - observed)
        r, g, b, nir = measured.transpose(2, 0, 1)

    # Fit dry terrestrial albedo only. The glint and colour of submerged
    # bars change with the sun and remain under the water shader's control.
    optical = np.zeros((*dem.shape, 4), dtype="f4")
    rgb = np.stack((r, g + 0.014, b + 0.005), axis=2)
    mask = np.clip(height + 0.22, 0.0, 1.0) * np.clip((nir - 0.029) * 20.0, 0.0, 1.0)
    light = np.minimum(0.49, np.maximum(0.005, rgb) * 1.08)
    optical[:, :, :3] = light * mask[:, :, None]
    optical[:, :, 3] = mask
    return height, optical


def bake(path, offline):
    CACHE.mkdir(parents=True, exist_ok=True)
    hashes = {
        name: digest
        for digest, name in map(
            str.split, Path(__file__).with_suffix(".sha256").read_text().splitlines()
        )
    }
    pages = []
    for island in ISLANDS:
        dem = elevation(island, hashes, offline)
        height, colour = model(island, dem, reflectance(island, hashes, offline))
        with (
            rio.io.MemoryFile() as buffer,
            buffer.open(
                driver="GTiff",
                width=height.shape[1],
                height=height.shape[0],
                count=1,
                dtype="float32",
                crs=island.epsg,
                transform=island.origin,
                nodata=-9999.0,
            ) as src,
        ):
            src.write(height, 1)
            for z in range(10, 16):
                pages.extend(
                    relief.grid(
                        src,
                        z,
                        colour,
                        crs=island.epsg,
                        shallow=True,
                        image_crs=island.epsg,
                        image_transform=island.origin,
                    )
                )
            print(f"{island.name} complete, {len(pages)} cumulative pages", flush=True)
    relief.write_pages(path, pages, shallow=True)


def verify(path):
    probes = {
        (-20.245896, 149.020464): (26.0, 38.0, (13, 12, 2, 255)),
        (-20.252, 149.019): (-2.9, -1.0, (0, 0, 0, 0)),
        (-20.259, 149.022): (-1.0, -0.08, (0, 0, 0, 0)),
        (-20.264, 149.02852): (0.3, 2.5, (207, 206, 208, 255)),
        (24.165, -76.438): (1.1, 3.8, (144, 133, 110, 255)),
        (24.16, -76.472): (-2.8, -0.7, (0, 0, 0, 0)),
        (24.18, -76.38): (-46.0, -34.0, (0, 0, 0, 0)),
    }
    relief.verify_pages(path, probes, shallow=True)


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--offline", action="store_true")
    cli.add_argument("--verify", action="store_true")
    args = cli.parse_args()
    if args.verify:
        verify(PACK)
        return
    PACK.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=PACK.parent) as work:
        temp = Path(work) / PACK.name
        bake(temp, args.offline)
        verify(temp)
        temp.replace(PACK)


if __name__ == "__main__":
    main()
