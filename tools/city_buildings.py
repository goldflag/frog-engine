#!/usr/bin/env python3
# /// script
# requires-python = ">=3.12"
# dependencies = [
#   "mapbox-earcut==2.1.0", "numpy==2.5.5", "pyarrow==26.0.1", "shapely==2.2.0",
# ]
# ///
"""Bake the Bay Area building mesh inputs. See city_buildings.md for provenance."""

import argparse
import hashlib
import math
import struct
import subprocess
import tempfile
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import mapbox_earcut
import numpy as np
import pyarrow as pa
import pyarrow.parquet as pq
import shapely as sh

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build/city-footprints"
OUTPUT = ROOT / "data/bay.buildings.bin"
HALF = 12_288
LAT, LON = 37.793, -122.433
DEGREE = math.pi * 6_371_000 / 180
SCALE = (DEGREE * math.cos(math.radians(LAT)), -DEGREE)
HEADER = struct.Struct("<4sIII")
RECORD = struct.Struct("<QIIIIffII")
INFERRED, RESIDENTIAL, COMMERCIAL, INDUSTRIAL, PITCHED = 1, 2, 4, 8, 16
PART, GUESSED_USE, FROM_FLOORS, FLAT, ADJUSTED_BASE = 32, 64, 128, 256, 512
BASE = "https://overturemaps-us-west-2.s3.us-west-2.amazonaws.com/release/2026-11-18.0/theme=buildings/"
# Intersecting files and row groups from Overture STAC and GeoParquet bbox statistics.
# Pin the SHA-256 of each footer range and all selected row-group ranges in order.
SOURCES = [
    (
        "building",
        "part-00032-fe017b87-59ff-5a3d-be72-4dec47f76c8a-c000.zstd.parquet",
        688004098,
        2 << 20,
        [162, 168, 169, 170, 171],
        "c1c7b326fe18c386cf091072c632b6084adc2008887bcef018fd4d78652772cb",
        "fbeb4f27cdd5b2a3520734b1e89e11db9c7dbf45652ff1a6e8c588d3f17d9d92",
    ),
    (
        "building",
        "part-00033-2dece19f-40d2-59e4-962f-4f5bf35d02c8-c000.zstd.parquet",
        730604323,
        2 << 20,
        [0, 1, 3, 4, 5, 6, 7, 9, 11, 12, 14, 33, 36, 37, 48],
        "cc3f8e514e909782237e5f3a98d0a83170220261bbfe0e730805f9d98d7b1f0e",
        "5748bf9c4da70289247f4775b6bade93ba9fcc9dc3ad43f2f39946e29d360df7",
    ),
    (
        "building_part",
        "part-00000-74dfba53-4a2a-5d69-a83d-c508588c736e-c000.zstd.parquet",
        640254653,
        4 << 20,
        [64],
        "8cd74c3723b73849e4ffc527b6213b0205ec7a270b296d58775088c678f64f1c",
        "994e22b1055ee659614bfc5abf6f94c96a0e4e0ff7aad670b18123ea2a7dd34b",
    ),
]
# These two bridge assemblies lack the bridge_structure class in this release.
BRIDGE_TOWERS = {
    "ae5b43e7-c025-4bbe-994c-1f018f56e141",
    "d79d767d-007f-45d8-8918-2cfe17ebbf64",
}
# Keep one outline for each custom landmark so a single replacement removes it cleanly.
LANDMARKS = {
    "1a775ae1-a1c0-4f4c-b429-77b3e05d2306",  # Palace of Fine Arts
    "c5cbfced-fe3d-43ce-9d7a-63302127f0f9",  # Sutro Tower
    "626a57f8-ccf3-497d-a764-266e91e9253d",  # Salesforce Tower
    "68b6339c-54c7-4736-a228-01345e78bcdd",  # Ferry Building
    "17e14c4b-63a1-4426-b667-76c9407d19cd",  # Coit Tower
    "f2170db5-bfaf-4473-8ff6-b7e858d2a1b5",  # Transamerica Pyramid
}


def fetch(url, file, start, stop, offline):
    if file.is_file() and file.stat().st_size == stop - start:
        return file.read_bytes()
    if offline:
        raise FileNotFoundError(f"Missing range {file.name} in offline mode")
    data = subprocess.check_output(
        [
            "curl",
            "-fsS",
            "--retry",
            "3",
            "--max-time",
            "120",
            "--range",
            f"{start}-{stop - 1}",
            "--max-filesize",
            str(stop - start),
            url,
        ]
    )
    if len(data) != stop - start:
        raise ValueError(f"Truncated download of {file.name}")
    file.write_bytes(data)
    return data


def read_source(source, offline):
    kind, name, size, tail, groups, footer_sha, rows_sha = source
    url, file = BASE + f"type={kind}/{name}", CACHE / name
    footer = fetch(url, file.with_suffix(".footer"), size - tail, size, offline)
    if hashlib.sha256(footer).hexdigest() != footer_sha:
        raise ValueError(f"Invalid footer of {name}")
    meta = pq.read_metadata(pa.BufferReader(footer))

    def load(i):
        group = meta.row_group(i)
        chunks = [group.column(j) for j in range(group.num_columns)]
        offsets = [c.dictionary_page_offset or c.data_page_offset for c in chunks]
        start = min(offsets)
        stop = max(o + c.total_compressed_size for o, c in zip(offsets, chunks))
        return start, fetch(url, file.with_suffix(f".{i}.rg"), start, stop, offline)

    # Restore the original byte offsets in a sparse scratch file for the Parquet reader.
    with tempfile.TemporaryFile(dir=CACHE) as stream, ThreadPoolExecutor(4) as pool:
        stream.write(b"PAR1")
        stream.seek(size - tail)
        stream.write(footer)
        digest = hashlib.sha256()
        for offset, data in pool.map(load, groups):
            stream.seek(offset)
            stream.write(data)
            digest.update(data)
        if digest.hexdigest() != rows_sha:
            raise ValueError(f"Invalid row groups of {name}")
        columns = [
            "id",
            "geometry",
            "height",
            "min_height",
            "num_floors",
            "is_underground",
            "facade_color",
            "roof_shape",
        ]
        columns += ["class", "subtype"] if kind == "building" else ["building_id"]
        return pq.ParquetFile(stream).read_row_groups(groups, columns=columns)


def project(table):
    polygons = sh.from_wkb(table["geometry"].to_numpy())
    polygons = sh.transform(polygons, lambda xy: (xy - (LON, LAT)) * SCALE)
    center = sh.get_coordinates(sh.centroid(polygons))
    keep = np.max(np.abs(center), axis=1) < HALF
    keep &= ~table["is_underground"].to_numpy().astype(bool)
    if "class" in table.column_names:
        keep &= ~np.isin(
            table["class"].to_numpy(),
            [
                "bridge_structure",
                "houseboat",
                "roof",
                "carport",
                "shelter",
                "grandstand",
            ],
        )
    buildings = table.drop(["geometry", "is_underground"]).filter(keep).to_pylist()
    for row, geom in zip(buildings, polygons[keep]):
        row["poly"] = geom
    return buildings


def split(buildings, parts):
    """Use a complete set of detailed volumes, or keep the outer shell."""
    grouped = defaultdict(list)
    for part in parts:
        grouped[part["building_id"]].append(part)
    for row in buildings:
        if row["id"] in BRIDGE_TOWERS:
            continue
        group = grouped.get(row["id"])
        if not group or row["id"] in LANDMARKS or len(group) < 2:
            yield row
            continue
        # Never lose a tower when only its annex or penthouse has been mapped.
        usable = sorted(
            (p for p in group if p["height"] or p["num_floors"]), key=lambda p: p["id"]
        )
        if (
            not usable
            or sh.union_all([p["poly"] for p in usable]).area < row["poly"].area * 0.965
        ):
            yield row
            continue
        top = row["height"] or 0
        floors = row["num_floors"] or max(p["num_floors"] or 0 for p in usable)
        rise = top / floors if top and floors else 3.3
        volumes = []
        for part in usable:
            item = dict(row, **part)
            item["rise"] = rise if 2.5 <= rise <= 5.0 else 3.3
            item["roof_shape"] = part["roof_shape"] or row["roof_shape"]
            item["facade_color"] = part["facade_color"] or row["facade_color"]
            volumes.append(item)
        if (
            top
            and max(p["height"] or p["num_floors"] * p["rise"] for p in volumes)
            < 0.9 * top
        ):
            yield row
        else:
            yield from volumes


def stable_id(key):
    return int.from_bytes(
        hashlib.blake2b(
            key.encode("ascii"), digest_size=8, person=b"FrogBay1"
        ).digest(),
        "little",
    )


def attributes(row, area, x, z, fid):
    use = row["subtype"]
    height = row["height"]
    flags = PART if "building_id" in row else 0
    if use is None:
        flags |= GUESSED_USE
        if area < 420 and (not height or height < 23):
            use = "residential"
        elif area > 1100 and x > 1700 and z > 2900 and (not height or height < 18):
            use = "industrial"
        elif area > 420 or (height and height >= 23):
            use = "commercial"
    flags |= {
        "residential": RESIDENTIAL,
        "commercial": COMMERCIAL,
        "industrial": INDUSTRIAL,
    }.get(use, 0)
    roof = row["roof_shape"]
    if roof in (
        "gabled",
        "hipped",
        "half-hipped",
        "gambrel",
        "pyramidal",
        "mansard",
        "saltbox",
    ):
        flags |= PITCHED
    elif roof == "flat":
        flags |= FLAT
    if not height:
        flags |= INFERRED
        if row["num_floors"]:
            flags |= FROM_FLOORS
            height = row["num_floors"] * row.get(
                "rise", 3.1 if flags & RESIDENTIAL else 3.65
            )
        elif area < 45 or row["class"] in ("garage", "shed", "hut", "garages"):
            height = 3.1
        elif flags & RESIDENTIAL:
            height = 6.15 + (fid % 4 == 0) * 3.1
        elif flags & INDUSTRIAL:
            height = 8.5
        else:
            height = 3.65 * (2 + fid % 3)
    base = row["min_height"] or 0
    color = row["facade_color"] or ""
    rgb = int(color[1:], 16) if len(color) == 7 and color.startswith("#") else 0
    return height, base, flags, rgb


def simplify(polygons, areas, detailed):
    # Apply the same changes to both sides of each shared party wall. Independent
    # Douglas–Peucker cuts can leave a sliver of two coplanar roofs at a boundary.
    shared = (
        (~detailed) & (areas < 650) & sh.is_empty(sh.coverage_invalid_edges(polygons))
    )
    result = sh.simplify(
        polygons, np.where(detailed, 0.16, 0.53), preserve_topology=False
    )
    result[shared] = sh.coverage_simplify(polygons[shared], 1.7)
    # Keep original narrow lots when simplification moves an edge too far.
    bad = (
        (sh.get_type_id(result) != 3)
        | (np.abs(sh.area(result) - areas) > 0.075 * areas)
        | (sh.hausdorff_distance(result, polygons) > 1.5)
    )
    result[bad] = sh.simplify(polygons[bad], 0.09)
    return sh.orient_polygons(result)


def reconcile(entries):
    # In the original map some roofs are represented twice, for example by a
    # freestanding outline nested in an equivalent part of a larger complex.
    polys = np.asarray([entry[3] for entry in entries])
    centers = sh.point_on_surface(polys)
    tree = sh.STRtree(polys)
    a, b = tree.query(centers, predicate="within")
    areas = sh.area(polys)
    candidates = (areas[a] < areas[b]) | ((areas[a] == areas[b]) & (a > b))
    a, b = a[candidates], b[candidates]
    covered = sh.area(sh.intersection(polys[a], polys[b])) > areas[a] * 0.94
    discard = set()
    for i, j in zip(a[covered], b[covered]):
        h, base = entries[i][2][:2]
        roof, bottom = entries[j][2][:2]
        if bottom <= base and h <= roof + 0.1:
            discard.add(i)
    # Some raised parts sit on unmapped columns, or the omitted supporting
    # outlines were too small to render. Lower only their unsupported bases.
    for i, (cell, fid, attrs, poly) in enumerate(entries):
        roof, base, flags, rgb = attrs
        if base <= 0 or i in discard:
            continue
        adjacent = tree.query(poly, predicate="dwithin", distance=0.5)
        support = max(
            (
                entries[j][2][0]
                for j in adjacent
                if j not in discard and entries[j][2][1] < base
            ),
            default=0,
        )
        if support < base - 0.05:
            entries[i] = (cell, fid, (roof, support, flags | ADJUSTED_BASE, rgb), poly)
    return [r for i, r in enumerate(entries) if i not in discard]


def prepare(rows):
    # GEOS resolves equal-cost vertex removals in input order. Canonicalize
    # before simplifying shared walls, independently of tile or worker order.
    rows.sort(key=lambda row: row["id"])
    polygons, owner = sh.get_parts([r["poly"] for r in rows], return_index=True)
    # An outlying component of a multipolygon can extend beyond the packed raster.
    bounds = sh.box(-HALF, -HALF, HALF, HALF)
    border = np.max(np.abs(sh.bounds(polygons)), axis=1) > HALF
    polygons[border] = sh.intersection(polygons[border], bounds)
    polygons, index = sh.get_parts(polygons, return_index=True)
    owner = owner[index]
    polygons = sh.polygons(sh.get_exterior_ring(polygons))
    areas = sh.area(polygons)
    xy = sh.get_coordinates(sh.centroid(polygons))
    tall = np.array([(rows[i]["height"] or 0) >= 30 for i in owner])
    polygons = simplify(polygons, areas, tall)
    parts = np.zeros(len(rows), dtype=int)
    result = []
    for j, i in enumerate(owner):
        row = rows[i]
        component = parts[i]
        parts[i] += 1
        if areas[j] < (4 if "building_id" in row else 9):
            continue
        key = row["id"] if component == 0 else f"{row['id']}/{component}"
        fid = stable_id(key)
        x, z = xy[j]
        attrs = attributes(row, areas[j], x, z, fid)
        if attrs[0] - attrs[1] < 1 or attrs[1] < 0:
            continue
        cell = (math.floor(z / 256), math.floor(x / 256))
        result.append((cell, fid, attrs, polygons[j]))
    result.sort(key=lambda v: (v[0], v[1]))
    return reconcile(result)


def pack(entries):
    records, points, indices = bytearray(), bytearray(), bytearray()
    rings = sh.get_exterior_ring([entry[3] for entry in entries])
    coordinates = sh.get_coordinates(rings).astype("<f4")
    starts = np.cumsum(sh.get_num_coordinates(rings), dtype=np.int64)
    start = 0
    ring_end = np.empty(1, dtype=np.uint32)
    for (_, fid, attrs, poly), end in zip(entries, starts):
        vertices = coordinates[start : end - 1]
        start = end
        if len(vertices) > 255:
            vertices = sh.get_coordinates(poly.simplify(1.5).exterior).astype("<f4")[
                :-1
            ]
        ring_end[0] = len(vertices)
        tris = mapbox_earcut.triangulate_float32(vertices, ring_end)
        if len(tris) != (len(vertices) - 2) * 3 or len(vertices) > 255:
            raise ValueError(
                f"Invalid triangulation for {fid}, {len(vertices)} points, {len(tris)} indices"
            )
        records.extend(
            RECORD.pack(
                fid,
                len(points) // 8,
                len(vertices),
                len(indices) // 4,
                len(tris),
                *attrs,
            )
        )
        points.extend(vertices.tobytes())
        indices.extend(tris.astype("<u4", copy=False).tobytes())
    return b"".join(
        (
            HEADER.pack(b"FB03", len(entries), len(points) // 8, len(indices) // 4),
            records,
            points,
            indices,
        )
    )


def verify(blob):
    magic, count, npoints, nindices = HEADER.unpack_from(blob)
    if (
        magic != b"FB03"
        or len(blob) != HEADER.size + count * RECORD.size + npoints * 8 + nindices * 4
    ):
        raise ValueError("Invalid building file header or length")
    offset = HEADER.size
    records = np.frombuffer(
        blob, dtype="<u8,<u4,<u4,<u4,<u4,<f4,<f4,<u4,<u4", count=count, offset=offset
    )
    fid, v, nv, i, ni, height, base, flags, color = [
        records[name] for name in records.dtype.names
    ]
    offset += count * RECORD.size
    pts = (
        np.frombuffer(blob, dtype="<f4", count=npoints * 2, offset=offset)
        .reshape((-1, 2))
        .astype(float)
    )
    indices = np.frombuffer(blob, dtype="<u4", offset=offset + npoints * 8)
    if (
        not 200_000 <= count <= 230_000
        or len(np.unique(fid)) != count
        or not np.isin([stable_id(key) for key in LANDMARKS], fid).all()
        or not (color <= 0xFFFFFF).all()
        or not (flags < 1024).all()
        or not ((height >= base + 1) & (base >= 0) & (height <= 330)).all()
        or not ((nv >= 3) & (nv <= 255) & (ni == (nv - 2) * 3)).all()
        or not np.array_equal(v + nv, np.cumsum(nv))
        or not np.array_equal(i + ni, np.cumsum(ni))
        or nv.sum() != npoints
        or ni.sum() != nindices
        or not (np.abs(pts) <= HALF).all()
        or not (indices < np.repeat(nv, ni)).all()
    ):
        raise ValueError("Invalid feature or out-of-range index")
    after = np.arange(npoints) + 1
    after[v + nv - 1] = v
    cross = pts[:, 0] * pts[after, 1] - pts[:, 1] * pts[after, 0]
    twice_area = np.add.reduceat(cross, v)
    tri = (indices + np.repeat(v, ni)).reshape(-1, 3)
    ab = pts[tri[:, 1]] - pts[tri[:, 0]]
    ac = pts[tri[:, 2]] - pts[tri[:, 0]]
    signs = ab[:, 0] * ac[:, 1] - ab[:, 1] * ac[:, 0]
    if (
        not (twice_area > 0).all()
        or not (signs > 0).all()
        or not np.allclose(np.add.reduceat(signs, i // 3), twice_area, atol=0.0001)
    ):
        raise ValueError(
            f"Inverted triangles or incomplete roofs ({np.count_nonzero(signs <= 0)} nonpositive)"
        )
    print(
        f"Verified {count:,} volumes, {npoints:,} points (max {nv.max()}), {nindices:,} indices"
    )
    print(
        f"Reported heights {np.count_nonzero((flags & INFERRED) == 0):,}, "
        f"parts {np.count_nonzero(flags & PART):,}, raised bases {np.count_nonzero(base):,}"
    )
    print(f"SHA-256 {hashlib.sha256(blob).hexdigest()}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--offline", action="store_true", help="Only read the local source cache"
    )
    checks = parser.add_mutually_exclusive_group()
    checks.add_argument(
        "--verify", action="store_true", help="Check existing data without rebuilding"
    )
    checks.add_argument(
        "--check-order", action="store_true", help="Compare with a reversed-order bake"
    )
    args = parser.parse_args()
    if args.verify:
        verify(OUTPUT.read_bytes())
        return
    CACHE.mkdir(parents=True, exist_ok=True)
    buildings = project(
        pa.concat_tables([read_source(s, args.offline) for s in SOURCES[:2]])
    )
    parts = project(read_source(SOURCES[2], args.offline))
    print(
        f"Selected {len(buildings):,} building outlines and {len(parts):,} parts",
        flush=True,
    )
    blob = pack(prepare(list(split(buildings, parts))))
    verify(blob)
    if args.check_order:
        alternate = pack(prepare(list(split(reversed(buildings), reversed(parts)))))
        if alternate != blob:
            raise ValueError("Dependence on source order detected")
        print("Reversing the input produced the same bytes")
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as staging:
        staged = Path(staging) / OUTPUT.name
        staged.write_bytes(blob)
        staged.replace(OUTPUT)


if __name__ == "__main__":
    main()
