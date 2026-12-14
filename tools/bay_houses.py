#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "scipy>=1.15,<2", "shapely>=2.1,<3"]
# ///
"""Match residential parcel centroids to the existing Bay building footprints.

See alamo.md for data sources and limitations. Only architectural fields are
requested. The result is an optional byte per FB03 feature, in source order.
"""

import argparse
import csv
import hashlib
import math
import struct
import subprocess
from collections import Counter, defaultdict

import numpy as np
import shapely
from bay_trees import DATA, DEG, LAT, LON, ROOT, outlines

WORK = ROOT / ".build/sf-ages"
DEST = DATA / "bay.houses.bin"
URL = "https://data.sfgov.org/resource/wv5m-vpq2.csv"
SELECT = "the_geom,year_property_built,number_of_stories,construction_type,use_code"
WHERE = (
    "closed_roll_year=2025 and year_property_built is not null and the_geom is not null"
)
DIGEST = "9a5c6300d4574f42c74a36777f674fec5af3917aaf82a050f8e74afc1db3101e"


def fetch():
    WORK.mkdir(exist_ok=True, parents=True)
    path = WORK / "2025.csv"
    if not path.is_file():
        temporary = path.with_suffix(".part")
        subprocess.run(
            [
                "curl",
                "--retry",
                "3",
                "--max-time",
                "180",
                "--compressed",
                "-fsSLG",
                URL,
                "--data-urlencode",
                "$select=" + SELECT,
                "--data-urlencode",
                "$where=" + WHERE,
                "--data-urlencode",
                "$order=row_id",
                "--data-urlencode",
                "$limit=300000",
                "-o",
                temporary,
            ],
            check=True,
        )
        temporary.replace(path)
    if hashlib.sha256(path.read_bytes()).hexdigest() != DIGEST:
        raise ValueError(f"Assessor roll changed. Review {path} before updating DIGEST")
    return path


def centroid_data(path):
    at = defaultdict(Counter)
    with path.open(newline="") as f:
        for row in csv.DictReader(f):
            if row["use_code"] not in ("SRES", "MRES"):
                continue
            try:
                year = int(row["year_property_built"])
                levels = float(row["number_of_stories"] or "0")
                lng, lat = map(float, row["the_geom"][7:-1].split())
            except ValueError:
                continue
            if not (1840 <= year <= 2026 and 0 <= levels <= 5):
                continue
            # The year can blend original and newer construction. Retain
            # only its era. Class D is wood framing, not proof of cladding.
            era = 1 + sum(year >= start for start in (1906, 1919, 1941, 1961, 1989))
            wood = row["construction_type"] in ("D", "WOO")
            mult = row["use_code"] == "MRES"
            floors = int(levels + 0.5)
            x = (lng - LON) * DEG * math.cos(math.radians(LAT))
            z = (LAT - lat) * DEG
            signature = era | (wood << 3) | (floors << 4) | (mult << 7)
            at[x, z][signature] += 1
    # Condominium records at the same centroid get one vote. Drop ties.
    keep = {}
    for point, counts in at.items():
        ((key, n), *others) = counts.most_common()
        if n > sum(count for _, count in others):
            keep[point] = key
    return shapely.points(list(keep)), np.array(list(keep.values()), dtype=np.uint8)


def associate(records, rings, pts, hints):
    # Avoid additions, sheds and explicitly commercial or industrial uses.
    flags, height = records["f7"], records["f5"]
    select = np.flatnonzero(
        (records["f6"] == 0)
        & (flags & (2 | 4 | 8 | 32) == 2)
        & (height > 4.5)
        & (height < 17.0)
    )
    buildings = shapely.polygons(rings[select])
    area = shapely.area(buildings)
    valid = (area >= 47.5) & (area <= 515.0) & shapely.is_valid(buildings)
    select, buildings = select[valid], buildings[valid]
    # If the centroid falls just outside the house allow 2.2 m of yard.
    # Require separation from the second nearest alternative, and reject
    # houses claimed by more than one distinct centroid.
    parcels, houses = shapely.STRtree(buildings).query(pts, "dwithin", distance=3.6)
    distance = shapely.distance(buildings[houses], pts[parcels])
    order = np.lexsort((distance, parcels))
    parcels, houses, distance = parcels[order], houses[order], distance[order]
    first = np.r_[True, np.diff(parcels) != 0]
    gap = np.r_[np.diff(distance), np.inf]
    accept = first & (distance <= 2.2) & (np.roll(first, -1) | (gap > 1.4))
    ids = houses[accept]
    solo = np.bincount(ids)[ids] == 1
    output = np.zeros(len(records), np.uint8)
    output[select[ids[solo]]] = hints[parcels[accept][solo]]
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--verify", action="store_true", help="compare with the shipped pack"
    )
    args = parser.parse_args()
    pts, hints = centroid_data(fetch())
    records, rings = outlines()
    values = associate(records, rings, pts, hints)
    fingerprint = 2166136261
    for byte in records.tobytes():
        fingerprint = ((fingerprint ^ byte) * 16777619) & 0xFFFFFFFF
    result = struct.pack("<4sII", b"FHB1", len(values), fingerprint) + values.tobytes()
    print(
        "Residential centroids",
        len(pts),
        "matched",
        np.count_nonzero(values),
        "of",
        len(values),
        "buildings",
    )
    print("Construction eras", np.bincount(values & 7)[1:])
    if args.verify:
        if result != DEST.read_bytes():
            raise ValueError(f"Rebuild differs from {DEST}")
    else:
        DEST.write_bytes(result)
    print(DEST.name, hashlib.sha256(result).hexdigest())


if __name__ == "__main__":
    main()
