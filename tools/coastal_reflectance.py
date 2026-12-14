"""A cloud-masked surface-reflectance mosaic for coastal_relief.py.

Use the horizontal survey gradient and the solar angles of each pass to
reduce baked-in mountain shading. Leave actual hill shadows to the engine.
"""

import hashlib
import math
import tempfile
from pathlib import Path

import numpy as np
import rasterio as rio
from rasterio.warp import Resampling, reproject
from rasterio.windows import Window
from scipy.ndimage import distance_transform_edt, gaussian_filter, maximum_filter

CACHE = Path(__file__).resolve().parents[1] / ".build" / "kauai" / "s2"
AWS = "https://sentinel-cogs.s3.us-west-2.amazonaws.com/sentinel-s2-l2a-cogs"
# ESA acquisition, azimuth clockwise from true north, solar altitude.
SCENES = [
    ("S2B_4QDK_20250502_0_L2A", 106.69757, 71.09441),
    ("S2C_4QDK_20250517_0_L2A", 95.00682, 72.42368),
    ("S2C_4QDK_20250716_0_L2A", 88.70499, 70.45100),
    ("S2C_4QDK_20250825_0_L2A", 118.19229, 67.57931),
    ("S2C_4QDK_20250904_0_L2A", 126.59502, 65.97586),
    ("S2C_4QDK_20250924_0_L2A", 141.12854, 61.42159),
]
BANDS = {"red": "B04", "green": "B03", "blue": "B02", "nir": "B08", "scl": "SCL"}
WINDOW = (2048, 3072, 3072, 3072)
TARGET = rio.Affine(10, 0, 399960 + WINDOW[0] * 10, 0, -10, 2500020 - WINDOW[1] * 10)
CRS = "EPSG:32604"
CROP = (slice(824, 3000), slice(124, 2924))
TRANSFORM = TARGET * rio.Affine.translation(CROP[1].start, CROP[0].start)
SHAPE = tuple(s.stop - s.start for s in CROP)


def observe(
    scene,
    band,
    hashes,
    offline,
    *,
    cache_dir=CACHE,
    bounds=WINDOW,
    crs=CRS,
    transform=TARGET,
):
    cache = cache_dir / f"{scene}-{band}.npy"
    scale = 2 if band == "scl" else 1
    dtype = np.dtype("u1" if scale == 2 else "<u2")
    shape = (bounds[3] // scale, bounds[2] // scale)

    def valid(a):
        return (
            a.shape == shape
            and a.dtype == dtype
            and a.flags.c_contiguous
            and hashlib.sha256(a).hexdigest() == hashes[cache.name]
        )

    if cache.is_file():
        try:
            data = np.load(cache, mmap_mode="r", allow_pickle=False)
        except (ValueError, OSError, EOFError):
            data = None
        if isinstance(data, np.ndarray) and valid(data):
            return data
        del data
    if offline:
        raise ValueError(f"Invalid or missing source window {cache.name}")
    _, tile, date, *_ = scene.split("_")
    tile_path = f"{tile[:-3]}/{tile[-3]}/{tile[-2:]}"
    url = f"{AWS}/{tile_path}/{date[:4]}/{int(date[4:6])}/{scene}/{BANDS[band]}.tif"
    with (
        rio.Env(
            GDAL_DISABLE_READDIR_ON_OPEN="EMPTY_DIR",
            CPL_VSIL_CURL_ALLOWED_EXTENSIONS=".tif",
            GDAL_HTTP_TIMEOUT="45",
            GDAL_HTTP_MAX_RETRY=2,
            GDAL_HTTP_RETRY_DELAY="2",
        ),
        rio.open(url) as source,
    ):
        window = Window(*(v // scale for v in bounds))
        if source.crs != crs or source.window_transform(
            window
        ) != transform * rio.Affine.scale(scale):
            raise ValueError(f"Unexpected georeferencing for {url}")
        data = source.read(1, window=window).astype(dtype, copy=False)
    if not valid(data):
        raise ValueError(f"Observation changed for {url}")
    cache_dir.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=cache_dir) as work:
        tmp = Path(work) / cache.name
        np.save(tmp, data)
        tmp.replace(cache)
    return data


def mosaic(survey, offline):
    hashes = {
        name: digest
        for digest, name in map(
            str.split, Path(__file__).with_suffix(".sha256").read_text().splitlines()
        )
    }
    dem = np.empty(SHAPE, dtype="f4")
    reproject(
        rio.band(survey, 1),
        dem,
        src_crs="EPSG:4326",
        src_transform=survey.transform,
        dst_crs=CRS,
        dst_transform=TRANSFORM,
        dst_nodata=-9999.0,
        resampling=Resampling.bilinear,
        num_threads=3,
    )
    # The DEM and satellite bands have finite, slightly different point
    # spread functions. Suppress gradients below the common resolution.
    south, east = np.gradient(gaussian_filter(np.maximum(dem, 0.0), 1.07), 10.0)
    norm = np.sqrt(1.0 + east**2 + south**2)
    colours = []
    for scene, azimuth, altitude in SCENES:
        print(f"Combining {scene}", flush=True)
        scl = (
            observe(scene, "scl", hashes, offline)
            .repeat(2, axis=0)
            .repeat(2, axis=1)[CROP]
        )
        cloudy = maximum_filter((scl == 0) | (scl >= 8), size=11)
        # The Earth Search BOA-offset-applied collection is already
        # harmonised across the 2022 processing change. Zero is nodata.
        r, g, b, nir = [
            observe(scene, c, hashes, offline)[CROP].astype("f4") * 0.0001
            for c in ("red", "green", "blue", "nir")
        ]
        ndvi = (nir - r) / np.maximum(0.002, nir + r)
        plant = np.clip((ndvi - 0.21) * 2.1, 0.0, 1.0)
        az = math.radians(azimuth)
        incidence = (
            1.0
            + (math.cos(az) * south - math.sin(az) * east)
            / math.tan(math.radians(altitude))
        ) / norm
        # Terrain correction is partial because leaves are rarely parallel
        # to the DEM. Bound the gain on shaded slopes and in steep clefts.
        energy = 0.43 + 0.57 * np.maximum(0.04, incidence)
        gain = np.clip(1.0 / energy, 0.86, 1.82) * (1.0 - 0.10 * plant)
        bad = (
            cloudy
            | (scl == 1)
            | (scl == 3)
            | (r + g + b < 0.020)
            | (b > 0.16) & (dem > 25.0)
            | (r == 0.0)
            | (g == 0.0)
            | (b == 0.0)
            | (dem <= -6.0)
        )
        rgb = np.stack((r, g, b), axis=2)
        # Residual veiling is strongest in the blue band. Dark forest
        # should retain chroma even under an oblique view of the canopy.
        rgb -= np.array([0.002, 0.003, 0.006], dtype="f4")
        rgb *= gain[:, :, None]
        rgb[bad] = np.nan
        colours.append(rgb)
    # Work in strips to bound scratch storage for the median. For isolated
    # holes, interpolate the nearest valid observation before resampling.
    import warnings

    output = np.empty((*SHAPE, 4), dtype="f4")
    with warnings.catch_warnings():
        warnings.filterwarnings(
            "ignore", "All-NaN slice encountered", category=RuntimeWarning
        )
        for y in range(0, SHAPE[0], 192):
            rows = slice(y, y + 192)
            block = np.stack([t[rows] for t in colours])
            output[rows, :, :3] = np.nanmedian(block, axis=0)
    del colours
    valid = np.isfinite(output[:, :, 0])
    dist, idx = distance_transform_edt(~valid, return_indices=True)
    output[:, :, :3] = output[idx[0], idx[1], :3]
    # Where the satellite view of the beach includes surf, return to the
    # water optics. Correct only terrestrial colours and the exposed sand.
    shore = np.clip((dem + 2.0) / 5.0, 0.0, 1.0)
    # At 10 m resolution the shore samples include foam, bright
    # toe wash and spray. Constrain very bright, flat intertidal
    # material to damp tan beach sand. Preserve the measured streaks
    # and the darker volcanic rock at the high-water line.
    sand = np.clip((21.0 - dem) / 13.0, 0.0, 1.0)
    sand *= np.clip((output[:, :, 0] - 0.133) / 0.108, 0.0, 1.0)
    sand *= np.clip((1.21 - norm) * 8.2, 0.0, 1.0)
    gain = np.array([0.767, 0.504, 0.538], dtype="f4")
    output[:, :, :3] *= 1.0 + sand[:, :, None] * (gain - 1.0)
    edge = np.minimum.reduce(
        np.broadcast_arrays(
            np.arange(SHAPE[0])[:, None],
            np.arange(SHAPE[1]),
            (SHAPE[0] - 1 - np.arange(SHAPE[0]))[:, None],
            SHAPE[1] - 1 - np.arange(SHAPE[1]),
        )
    )
    output[:, :, 3] = (
        np.minimum(np.clip(1.0 - dist / 8, 0.0, 1.0), np.clip(edge / 80.0, 0.0, 1.0))
        * shore
    )
    output[:, :, :3] = np.clip(output[:, :, :3], 0.004, 0.63) * output[:, :, 3:]
    return output


def project(grid, transform, shape, crs=CRS, origin=TRANSFORM):
    out = np.zeros((4, *shape), dtype="f4")
    reproject(
        grid.transpose(2, 0, 1),
        out,
        src_crs=crs,
        src_transform=origin,
        dst_crs="EPSG:3857",
        dst_transform=transform,
        resampling=Resampling.bilinear,
        num_threads=3,
        warp_mem_limit=120,
    )
    return out
