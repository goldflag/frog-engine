#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "scipy>=1.15,<2", "shapely>=2.1,<3"]
# ///
"""Reconcile the San Francisco Public Works street inventory with the Bay chart."""

import argparse
import csv
import hashlib
import math
import struct
import subprocess
from pathlib import Path

import numpy as np
import shapely
from scipy.spatial import cKDTree

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / "data"
WORK = ROOT / ".build/sf-trees"
OUT = DATA / "bay.street-trees.bin"
FICUS = DATA / "bay.ficus.bin"
URL = "https://data.sf.gov/resource/tkzw-k3nq.csv"
SELECT = (
    "treeid,latitude,longitude,planttype,species,mapdbh,dbhrange,legalstatus,siteinfo"
)
LIMIT = 200_000
LAT, LON = 37.793, -122.433
DEG = math.pi / 180 * 6371000
STEP = 0.375
HALF = 12288
FAN = {"Cordyline", "Washingtonia", "Trachycarpus", "Chamaerops", "Brahea", "Livistona"}
FEATHER = {"Phoenix", "Syagrus", "Archontophoenix", "Butia", "Jubaea", "Howea"}
CONIFER = {
    "Pinus",
    "Cupressus",
    "Abies",
    "Picea",
    "Thuja",
    "Pseudotsuga",
    "Cedrus",
    "Sequoia",
    "Sequoiadendron",
    "Araucaria",
    "Hesperocyparis",
    "Calocedrus",
}
SMALL = {
    "Prunus",
    "Malus",
    "Callistemon",
    "Lagerstroemia",
    "Pyrus",
    "Cercis",
    "Crataegus",
}
LARGE = {
    "Platanus",
    "Eucalyptus",
    "Ficus",
    "Ulmus",
    "Quercus",
    "Sequoia",
    "Metrosideros",
    "Populus",
}


def fetch():
    WORK.mkdir(parents=True, exist_ok=True)
    dst = WORK / "inventory.csv"
    if not dst.is_file():
        tmp = dst.with_suffix(".part")
        subprocess.run(
            [
                "curl",
                "--compressed",
                "--retry",
                "3",
                "--max-time",
                "120",
                "-fsSL",
                f"{URL}?$select={SELECT}&$limit={LIMIT}&$order=treeid",
                "-o",
                tmp,
            ],
            check=True,
        )
        tmp.replace(dst)
    return dst


def read_inventory(source):
    result = []
    count = 0
    with source.open(encoding="utf-8-sig", newline="") as f:
        for row in csv.DictReader(f):
            count += 1
            species = row["species"].strip()
            if (
                row["planttype"].lower() != "tree"
                or not species
                or row["legalstatus"] == "Permitted Site"
                or species.lower().startswith(
                    (
                        "stump",
                        "planting site",
                        "vacant",
                        "remove",
                        "empty",
                        "dead",
                        "no tree",
                    )
                )
            ):
                continue
            if not row["latitude"] or not row["longitude"]:
                continue
            x = (float(row["longitude"]) - LON) * DEG * math.cos(math.radians(LAT))
            z = (LAT - float(row["latitude"])) * DEG
            if not max(abs(x), abs(z)) < HALF - 12:
                continue
            # The inventory has no crown survey. Estimate height from genus
            # and the diameter class, with low variance on the same street.
            genus = species.split()[0]
            seed = int.from_bytes(
                hashlib.blake2s(row["treeid"].encode(), digest_size=4).digest(),
                "little",
            )
            dbh = float(row["mapdbh"] or 0)
            if not 1 <= dbh <= 80:
                dbh = {"1": 5, "2": 15, "3": 27}.get(row["dbhrange"], 6)
            conifer = genus in CONIFER
            kind = 1 if genus in FAN else 2 if genus in FEATHER else 0
            size = (
                1.15 if genus in LARGE or conifer else 0.79 if genus in SMALL else 0.95
            )
            if kind:
                size = {"Cordyline": 0.86, "Washingtonia": 1.57, "Phoenix": 1.35}.get(
                    genus, 1.09
                )
            height = (
                (2.28 + 1.57 * math.sqrt(dbh))
                * size
                * (0.87 + 0.26 * (seed & 65535) / 65535.0)
            )
            quarter = min(119, max(12, round(height * 4)))
            diameter = min(60, max(4, round(dbh * 1.27)))
            style = (
                quarter
                | (int(conifer) << 8)
                | (seed & 0xFFFE00)
                | (diameter << 24)
                | (kind << 30)
            )
            result.append((x, z, style, genus == "Ficus"))
    if not result or count >= LIMIT:
        raise ValueError(
            f"Unexpected inventory count {count}, check source or increase page limit"
        )
    print(
        f"Public Works inventory {count:,} records, {len(result):,} candidates on the chart"
    )
    data = np.array(result)
    return data[:, :2], data[:, 2].astype("<u4"), data[:, 3].astype(bool)


def outlines():
    src = DATA / "bay.buildings.bin"
    with src.open("rb") as f:
        magic, count, n, indices = struct.unpack("<4sIII", f.read(16))
        if (
            magic != b"FB03"
            or 16 + count * 40 + 8 * n + indices * 4 != src.stat().st_size
        ):
            raise ValueError("Invalid FB03 building pack")
        records = np.fromfile(f, "<u8,<u4,<u4,<u4,<u4,<f4,<f4,<u4,<u4", count)
        points = np.fromfile(f, "<f4", n * 2).reshape(n, 2)
    lengths = records["f2"]
    if (
        np.any(lengths < 3)
        or lengths.sum() != n
        or np.any(np.cumsum(lengths) - lengths != records["f1"])
    ):
        raise ValueError("Unordered or incomplete outlines")
    rings = shapely.linearrings(points, indices=np.repeat(np.arange(count), lengths))
    return records, rings


def footprints():
    records, rings = outlines()
    buildings = shapely.polygons(rings[records["f6"] < 10.0])
    # A roof that returns along the same line may enclose a courtyard.
    bad = ~shapely.is_valid(buildings)
    buildings[bad] = shapely.buffer(buildings[bad], 0)
    return shapely.STRtree(buildings)


class Streets:
    """Read the very same BC5 red channel as the curb and the CPU traffic."""

    def __init__(self):
        self.blocks = np.memmap(
            DATA / "bay.roads.bin", mode="r", dtype="<u8", shape=(2048, 2048, 2)
        )

    def texels(self, x, z):
        block = self.blocks[z >> 2, x >> 2, 0]
        a = (block & 255).astype(float)
        b = ((block >> 8) & 255).astype(float)
        shift = (16 + 3 * (4 * (z % 4) + x % 4)).astype(np.uint64)
        index = ((block >> shift) & 7).astype(float)
        n = np.where(a > b, 7, 5)
        return np.select(
            [index == 0, index == 1, index > n],
            [a, b, np.where(index == 7, 255.0, 0.0)],
            ((n + 1 - index) * a + (index - 1) * b) / n,
        )

    def curb(self, xy):
        u, v = (xy / 3 + 4095.5).T
        x, z = np.floor([u, v]).astype(int)
        low = (1 - u + x) * self.texels(x, z) + (u - x) * self.texels(x + 1, z)
        high = (1 - u + x) * self.texels(x, z + 1) + (u - x) * self.texels(x + 1, z + 1)
        return 12.8 - 0.1 * ((1 - v + z) * low + (v - z) * high)


def positions(packed):
    return np.stack((packed & 65535, packed >> 16), axis=-1) * STEP - HALF


def clear(xy, traits, streets, buildings):
    radius = (traits >> 24 & 63) * 0.01
    good = streets.curb(xy) >= 0.47 + radius
    water = np.memmap(DATA / "bay.water.bin", mode="r", dtype="u1", shape=(4096, 4096))
    ix, iz = np.floor(xy / 6 + 2048).astype(int).T
    good &= water[iz, ix] < 20
    nearby, _ = buildings.query(
        shapely.points(xy), predicate="dwithin", distance=1.18 + radius
    )
    good[nearby] = False
    base = np.fromfile(DATA / "bay.trees.bin", "<u4").reshape((-1, 2))
    distance, index = cKDTree(positions(base[:, 0])).query(xy)
    good &= distance > np.clip((base[index, 1] & 255) * 0.0625, 2.5, 5.0)
    return good


def pack(xy, traits, ficus, streets, buildings):
    # Compensate for a small mismatch between the municipal points and the
    # road atlas. Only move outwards, toward a pavement, by at most 1.65 m.
    # Reject a point if the corrected, quantized root still intersects a road.
    distance = streets.curb(xy)
    mask = (distance < 1.35) & (distance > -0.96)
    at = xy[mask]
    dx, dz = np.eye(2) * 0.85
    normal = np.stack(
        [streets.curb(at + d) - streets.curb(at - d) for d in [dx, dz]], axis=1
    )
    target = 0.94 + (traits[mask] >> 24 & 63) * 0.01
    length = np.maximum(0.71, np.linalg.norm(normal, axis=1))
    xy[mask] += normal * (np.clip(target - distance[mask], 0.0, 1.65) / length)[:, None]
    coord = np.rint((xy + HALF) / STEP).astype("<u4")
    packed = coord[:, 0] | (coord[:, 1] << 16)
    xy = positions(packed)
    keep = clear(xy, traits, streets, buildings)
    # Several records can designate a single planting pit. Retain the
    # largest tree in that pit, breaking ties by a stable variation seed.
    pairs = cKDTree(xy).query_pairs(2.21, output_type="ndarray")
    priority = (traits.astype(np.uint64) & 255) << 32 | traits
    order = np.lexsort((np.arange(len(traits)), priority))
    rank = np.argsort(order)
    pairs = pairs[keep[pairs].all(axis=1)]
    keep[pairs[np.arange(len(pairs)), np.argmin(rank[pairs], axis=1)]] = False
    key = (packed & 0xFE00FE00)[keep]
    order = np.argsort(key, kind="stable")
    trees = np.stack([packed[keep], traits[keep]], axis=-1)[order]
    return trees, ficus[keep][order]


def species_pack(trees, ficus):
    # The companion contains one bit for each record in the original
    # packed order. Fingerprint the base data to reject stale overlays.
    fingerprint = 2166136261
    for byte in trees.astype("<u4").tobytes():
        fingerprint = ((fingerprint ^ byte) * 16777619) & 0xFFFFFFFF
    return struct.pack("<4sII", b"FCF1", len(trees), fingerprint) + np.packbits(
        ficus, bitorder="little"
    ).tobytes()


def verify_ficus(trees):
    src = FICUS.read_bytes()
    kinds = np.unpackbits(
        np.frombuffer(src[12:], np.uint8), bitorder="little"
    )[: len(trees)]
    if (
        len(kinds) != len(trees)
        or src != species_pack(trees, kinds)
        or np.any(trees[kinds != 0, 1] & 0xC0000100)
    ):
        raise ValueError("Invalid or mismatched Ficus species file")
    print(f"Verified {kinds.sum():,} Ficus trees, {len(src):,} bytes")


def verify(trees, streets, buildings):
    pos, traits = trees.T
    key = pos & 0xFE00FE00
    xy = positions(pos)
    if (
        not (0 < len(pos) < LIMIT)
        or np.any(key[1:] < key[:-1])
        or np.any(np.abs(xy) >= HALF - 6)
    ):
        raise ValueError("Invalid street tree cells")
    if (
        np.any((traits & 255) < 12)
        or np.any((traits & 255) > 119)
        or np.any((traits >> 30) > 2)
    ):
        raise ValueError("Invalid street tree profile")
    if not clear(xy, traits, streets, buildings).all() or cKDTree(xy).query_pairs(2.21):
        raise ValueError("Trunk, roadway, water or footprint collision")
    print(
        f"Verified {len(pos):,} trees in {len(np.unique(key)):,} clusters, {np.sum((traits >> 30) != 0):,} palms, {np.sum((traits & 256) != 0):,} conifers"
    )
    print(
        f"Minimum trunk centre setback {streets.curb(xy).min():.2f} m, SHA256 {hashlib.sha256(trees.tobytes()).hexdigest()}"
    )


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, help="Use a saved tkzw-k3nq CSV export")
    parser.add_argument(
        "--verify", action="store_true", help="Check the existing pack offline"
    )
    args = parser.parse_args()
    streets = Streets()
    buildings = footprints()
    if args.verify:
        if OUT.stat().st_size % 8:
            raise ValueError("Truncated street tree pack")
        trees = np.fromfile(OUT, "<u4").reshape(-1, 2)
        verify(trees, streets, buildings)
        if FICUS.exists():
            verify_ficus(trees)
        return
    trees, ficus = pack(*read_inventory(args.source or fetch()), streets, buildings)
    verify(trees, streets, buildings)
    tmp = OUT.with_suffix(".tmp")
    trees.astype("<u4").tofile(tmp)
    tmp.replace(OUT)
    tmp = FICUS.with_suffix(".tmp")
    tmp.write_bytes(species_pack(trees, ficus))
    tmp.replace(FICUS)
    verify_ficus(trees)


if __name__ == "__main__":
    main()
