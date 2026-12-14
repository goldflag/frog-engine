#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#    "laspy==2.7.0", "lazrs==0.8.2", "pyproj==3.8.0", "numpy==2.5.5", "scipy==1.18.1",
# ]
# ///
"""Recover terrain, crowns and understorey from NYC's May 2017 topobathymetric survey."""

import argparse
import math
import struct
import subprocess
from hashlib import sha256
from pathlib import Path

import laspy
import numpy as np
from pyproj import Transformer
from scipy import ndimage as nd

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "data/central-park.bin"
LIDAR = ROOT / ".build/central_park/source"
SOURCE = "https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/9306"
# Four-metre terrain cells covering the park inside its perimeter roads.
LAT, LON = 40.7824521, -73.96553865
DEG = math.pi * 6371000 / 180
EAST = math.cos(math.radians(LAT)) * DEG
ANGLE = math.radians(28.892787)
C, S = math.cos(ANGLE), math.sin(ANGLE)
WIDTH, LENGTH, PITCH = 832, 4096, 4
TILES = {
    987217: "6c63e469a58f23059e07c692ac63c705bb9191bf9f1a2c22c98a18a845a09688",
    987220: "1043582c0f6fea02b340dc5aec99da4fe6411c4842196da72695d65d3ec8745f",
    990217: "4e7ba95f133f6f9ade085d772a1bcba7274fc62386888692e116d749f7ffd7ad",
    990220: "3ddad93c9ee2f8c4cdeb6e04c23f8620560cb126880cd4075f8356da0f67dc14",
    990222: "50aee6d1abe6448b9ffb03b8bafc39721c99a75c94bdbda8c8364b133a8c8465",
    992217: "881a80d3b9b57d339234f0ca99b54eb8679cadc42f8ca10c0f528d6a42f7d494",
    992220: "211638d28039f3b3a7235783364d2eff40fb839ca946470337121923003c9478",
    992222: "97f862dcb864bd6c5355af87e60e3fa69f90d119ab9255532c1f048697f2e5c8",
    992225: "c58ed25872c10c3b7d467184f13c9c30bf39d6f2d073f21d95bb5d979c7ce3db",
    992227: "8a0fd511d1430929b7611b232b208d9d90f4f5fb48eadc875a2c407b07e1520a",
    995222: "7a3ae393a7905e87c543b6abb17dee9f83bc6f367d9e6874c93e2c80fec4998e",
    995225: "9e990d4df6335e63af157899cd3c964313a31b317ed3ba446b6c8e4c18512492",
    995227: "7705e5e0e2797121df7fc19cba2f8a8229267442fdbe6145c90bf7ed7f80987a",
    995230: "82e18647b129beae6fc348992915d93ce2ffc642d5258424db309a1fd04d5227",
    997227: "cc786fe64866db72d5fd2c2e7f64fb6d67e04a268d889f1a6128d3dbf75a5051",
}


def file_for(index, offline):
    path = LIDAR / f"{index}.laz"
    if not path.is_file() and not offline:
        path.parent.mkdir(parents=True, exist_ok=True)
        temp = path.with_suffix(".part")
        subprocess.run(
            [
                "curl",
                "-fsSL",
                "--retry",
                "2",
                "--max-filesize",
                "220000000",
                f"{SOURCE}/20170504_{index}.copc.laz",
                "-o",
                str(temp),
            ],
            check=True,
        )
        if sha256(temp.read_bytes()).hexdigest() != TILES[index]:
            raise ValueError(f"Unexpected tile {index}")
        temp.replace(path)
    if sha256(path.read_bytes()).hexdigest() != TILES[index]:
        raise ValueError(f"Invalid tile {path}")
    return path


def plan(lon, lat):
    east, south = EAST * (lon - LON), DEG * (LAT - lat)
    return C * east + S * south + WIDTH / 2, C * south - S * east + LENGTH / 2


def packets(offline):
    """Return each packet in local coordinates without retaining point clouds."""
    for key in TILES:
        print(f"Reading {key}", flush=True)
        with laspy.open(file_for(key, offline)) as scan:
            to_geo = Transformer.from_crs(scan.header.parse_crs(), "EPSG:6318", always_xy=True)
            for packet in scan.chunk_iterator(800_000):
                x, y = plan(*to_geo.transform(np.asarray(packet.x), np.asarray(packet.y)))
                h = np.asarray(packet.z, dtype=np.float32)
                valid = (
                    (x >= 0)
                    & (x < WIDTH)
                    & (y >= 0)
                    & (y < LENGTH)
                    & (h > 3.0)
                    & (h < 105.0)
                    & (~np.asarray(packet.withheld, dtype=bool))
                )
                if not np.any(valid):
                    continue
                i, j = x[valid].astype(np.int32), y[valid].astype(np.int32)
                label = np.asarray(packet.classification)[valid]
                h = h[valid]
                yield j, i, h, label


def survey(offline):
    shape = (LENGTH, WIDTH)
    top, bottom = np.zeros(shape, np.float32), np.full(shape, 150.0, np.float32)
    ground = np.zeros(shape, np.float32)
    count = np.zeros(shape, np.uint16)
    for j, i, h, label in packets(offline):
        # Ground and hydro-flattened open water returns. Elevated
        # structures and bridge decks have their own world geometry.
        known = (label == 2) | (label == 9)
        index = (j[known], i[known])
        np.add.at(ground, index, h[known])
        np.add.at(count, index, 1)
        high = label == 1
        index = (j[high], i[high])
        np.maximum.at(top, index, h[high])
        np.minimum.at(bottom, index, h[high])
    present = count > 0
    # In the water and beneath occluding structures the nearest classified
    # return is more informative than the building or vegetation above it.
    flat = np.divide(ground, np.maximum(1, count))
    idx = nd.distance_transform_edt(~present, return_distances=False, return_indices=True)
    flat = flat[tuple(idx)]
    return flat, top, bottom


def grade(flat):
    # Low returns on the lake bottom and occasional stray rooftop returns
    # should not tip a whole terrain cell. Use a median before aggregation.
    h = nd.median_filter(flat, 3).reshape(LENGTH // PITCH, PITCH, WIDTH // PITCH, PITCH).mean((1, 3))
    # The upper level of Bethesda Terrace bridges a walkable vaulted arcade.
    # The model supplies the vault, landings and road. Cut a recess below
    # that geometry so downsampled shoulders cannot fill the underpass.
    row, col = np.indices(h.shape)
    a, b = plan(-73.9708331, 40.7743156)
    xx = (col + 0.5) * PITCH - a
    zz = (row + 0.5) * PITCH - b
    phi = ANGLE - math.radians(15.1)
    x = np.cos(phi) * xx - np.sin(phi) * zz
    z = np.sin(phi) * xx + np.cos(phi) * zz
    h[(np.abs(x) < 18) & (z > 37.0) & (z < 100.0)] = 16.75
    h[(np.abs(x) < 27.0) & (z > -20) & (z < 53.0)] = 16.95
    side_steps = (np.abs(x + 1.09) < 25.5) & (z >= 53.0) & (z < 62.0)
    h[side_steps] = np.minimum(h[side_steps], 16.95 + 0.63 * (z[side_steps] - 53.0))
    mall = (np.abs(x + 1.09) < 17.0) & (z >= 96.0) & (z < 114.0)
    h[mall] = np.clip(16.95 + 0.57 * (z[mall] - 96.0), 16.95, 23.41)
    # Seat the open dining gallery below its surveyed floorboards.
    a, b = plan(-73.9687425, 40.7753296)
    xx = (col + 0.5) * PITCH - a
    zz = (row + 0.5) * PITCH - b
    phi = ANGLE - math.radians(-13.0)
    x, z = np.cos(phi) * xx - np.sin(phi) * zz, np.sin(phi) * xx + np.cos(phi) * zz
    gallery = (x > -20.0) & (x < 9.0) & (abs(z) < 32.0)
    h[gallery] = np.minimum(h[gallery], 17.78)
    return np.rint(h * 16).astype("<u2")


def canopy(flat, top, bottom):
    # A roof and a crown may be equally tall. Prefer multiple, vertically
    # dispersed returns in a five metre neighbourhood and seek local peaks
    # in the smoothed height above terrain. These are crown tops, not trunks.
    dh = (top - flat).clip(0.0, 60.0)
    woody = top - bottom > np.maximum(2.2, 0.29 * dh)
    wooded = nd.uniform_filter(woody.astype(np.float32), size=5) > 0.16
    smoothed = nd.gaussian_filter(dh * wooded, 0.79)
    keep = (smoothed > 2.7) & (smoothed == nd.maximum_filter(smoothed, size=5))
    rows, cols = np.nonzero(keep & (dh > 3.8) & (dh < 40.0) & wooded)
    height = dh[rows, cols]

    # Estimate crown spread from the surrounding canopy, allowing a one
    # metre hole. An exposed tree has a short chord toward the clearing.
    # Overlapping crowns share a continuous surface in a closed stand.
    cover = nd.maximum_filter(np.where(woody, dh, 0.0), size=3)
    azimuth = np.arange(16) * (math.pi / 8.0)
    live = np.ones((len(rows), 16), bool)
    chord = np.ones_like(live, np.float32)
    for d in range(2, 17):
        x = cols[:, None] + np.rint(d * np.sin(azimuth)).astype(int)
        y = rows[:, None] + np.rint(d * np.cos(azimuth)).astype(int)
        live &= cover[y.clip(0, LENGTH - 1), x.clip(0, WIDTH - 1)] > 0.50 * height[:, None]
        chord += live
    spread = np.rint(3.0 + 11.0 * (chord.mean(axis=1) / height - 0.59)).clip(0, 7)
    return records(cols, rows, height, spread)


def records(cols, rows, height, spread):
    word = np.rint(height * 4).astype(np.uint16) | (spread.astype(np.uint16) << 8)
    return np.stack([cols, rows, word], axis=1).astype("<u2")


def low_returns(flat, offline):
    # Replay after terrain reconstruction. Beneath tall trees neither
    # the lowest nor the highest return alone can reveal the shrub layer.
    hist = np.zeros((*flat.shape, 4), np.uint16)
    peak = np.zeros_like(flat)
    for j, i, h, label in packets(offline):
        v = h - flat[j, i]
        keep = (label == 1) & (v >= 0.55) & (v < 4.55)
        j, i, v = j[keep], i[keep], v[keep]
        np.add.at(hist, (j, i, (v - 0.55).astype(np.int32)), 1)
        np.maximum.at(peak, (j, i), v)
    return hist, peak


def shrubs(hist, peak):
    # Dense returns in several layers suggest a clump of bushes. Reward
    # vertical spread and discount continuous tall growth, flat roofs
    # and isolated low points. Seek one apex per patch in this stratum.
    hits = hist[..., :3].astype(np.float32)
    low = hits.sum(axis=2)
    strata = (hits > 0).sum(axis=2).astype(np.float32)
    tall = hist[..., 3].astype(np.float32)
    evidence = np.minimum(1.0, low * 0.13) * (0.55 + 0.30 * strata - 0.38 * tall / (tall + low + 1.0))
    score = nd.gaussian_filter(evidence, 1.45) + 0.074 * nd.gaussian_filter(evidence, 0.69)
    rows, cols = np.nonzero((score == nd.maximum_filter(score, 9)) & (score > 0.46))
    # The local peak may include tall branches. Blend it with the return
    # centroid, omitting gaps between shrubs when estimating height.
    moment = hits @ np.array([1.05, 2.05, 3.05], np.float32)
    mean = nd.gaussian_filter(moment, 1.36) / np.maximum(0.001, nd.gaussian_filter(low, 1.36))
    high = nd.gaussian_filter(peak * evidence, 1.17) / np.maximum(0.01, nd.gaussian_filter(evidence, 1.17))
    height = (0.42 * high.clip(0, 3.5) + 0.58 * mean)[rows, cols].clip(1.0, 3.5)
    spread = np.rint((score[rows, cols] - 0.46) * 9.0).clip(0, 7)
    return records(cols, rows, height, spread)


def pack(flat, top, bottom, hist, peak):
    v = grade(flat)
    trees = canopy(flat, top, bottom)
    understorey = shrubs(hist, peak)
    crowns = np.concatenate((trees, understorey))
    if not 7000 <= len(trees) or not 2000 <= len(understorey) or len(crowns) > 22000:
        raise ValueError(f"Unexpected crown count {len(crowns)}")
    print(f"{len(trees)} treetops, {len(understorey)} shrub groups, {v.shape[0]} by {v.shape[1]} ground samples")
    body = v.tobytes() + crowns.tobytes()
    # FNV-1a, shared with tile_io.cpp.
    checksum = 2166136261
    for byte in body:
        checksum = ((checksum ^ byte) * 16777619) & 0xFFFFFFFF
    return struct.pack("<4sIII", b"FCP2", v.size, len(crowns), checksum) + body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true", help="Use verified local LAZ files only")
    parser.add_argument("--verify", action="store_true", help="Compare to the installed survey")
    opts = parser.parse_args()
    flat, top, bottom = survey(opts.offline)
    binary = pack(flat, top, bottom, *low_returns(flat, opts.offline))
    if opts.verify:
        if OUT.read_bytes() != binary:
            raise SystemExit("Central Park survey is stale")
    else:
        OUT.parent.mkdir(parents=True, exist_ok=True)
        temp = OUT.with_suffix(".tmp")
        temp.write_bytes(binary)
        temp.replace(OUT)
    print(f"{sha256(binary).hexdigest()}  {OUT}")


if __name__ == "__main__":
    main()
