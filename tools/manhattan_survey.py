#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "numpy==2.5.5", "pyogrio==0.13.0", "pyproj==3.8.0", "shapely==2.2.0",
# ]
# ///
"""Build Manhattan's ground-relative stepped roof volumes from the City's aerial survey."""

import argparse
import csv
import hashlib
import json
import math
import struct
import subprocess
from collections import Counter, defaultdict
from pathlib import Path

import numpy as np
import shapely as geo
from pyogrio import raw
from pyproj import Transformer

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build/manhattan_survey"
OUTPUT = ROOT / "data/manhattan-survey.bin"
ERAS = Path(__file__).with_name("manhattan_eras.txt")
ARCHIVE = "DA_WISE_Multipatch.zip"
URL = f"https://maps.nyc.gov/download/3dmodel/{ARCHIVE}"
DIGEST = "ebed3344182e4a1d5bafe2ba2e459a516a208ab2abd0681c6a91adaabdfb351e"
CURRENT = "https://data.cityofnewyork.us/resource/5zhs-2jue.geojson"
TREES = "https://data.cityofnewyork.us/resource/uvpi-gqnh.csv"
PLUTO = "https://data.cityofnewyork.us/resource/64uk-42ks.csv"
TREE_DIGEST = "d13b1a3b25eeee61834579c4834bea8c214d5a9edb40bf09af5d4765996496eb"
FEET = 1200 / 3937
WGS = Transformer.from_crs(2263, 4326, always_xy=True)
STATE = Transformer.from_crs(4326, 2263, always_xy=True)
COUNT = 1 << 14
SCALE = 49152
CODES = "X?BADMC"
RESIDENTIAL = "Xrbadmc"
OTHER = "X123456"


def download(path, url, filters=()):
    if path.is_file():
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_suffix(".download")
    cmd = [
        "curl",
        "--silent",
        "--show-error",
        "--fail",
        "--location",
        "--compressed",
        "--retry",
        "2",
        "--max-time",
        "300",
        "--user-agent",
        "FrogEngineManhattan/1.0 (https://github.com/goldflag/frog-engine)",
    ]
    if filters:
        cmd += ["--get"]
        for arg in filters:
            cmd += ["--data-urlencode", arg]
    subprocess.run([*cmd, url, "-o", str(tmp)], check=True)
    tmp.replace(path)


def city(path):
    """Borough 1 is entirely within these four delivery areas."""
    rows = []
    for slot in (12, 13, 15, 19):
        ds = f"/vsizip/{path}/DA_WISE_Multipatch/DA{slot}_3D_Buildings_Multipatch.gdb"
        _, _, wkbs, (bins, ids, sources) = raw.read(
            ds, where="BIN >= 1000000 AND BIN < 2000000"
        )
        rows.extend(
            zip(ids.tolist(), bins.tolist(), sources.astype(np.uint64).tolist(), wkbs)
        )
    return sorted(rows, key=lambda x: x[:3])


def faces(wkbs):
    # Ignore the vertical wall polygons. The horizontal rings for a
    # terrace and its inner setbacks appear separately in the GDB.
    shapes = geo.from_wkb(wkbs)
    parts, idx = geo.get_parts(shapes, return_index=True)
    valid = geo.area(parts) > 1.0
    parts, idx = parts[valid], idx[valid]
    z = geo.get_z(geo.get_point(geo.get_exterior_ring(parts), 0))
    start = np.searchsorted(idx, np.arange(len(wkbs) + 1))
    return geo.force_2d(parts), z, start


def lot_uses(current, links_file, pluto_file):
    """Classify tax lots without treating all buildings as shopfronts."""
    with links_file.open() as f:
        links = {int(row["doitt_id"]): row for row in csv.DictReader(f)}
    with pluto_file.open() as f:
        lots = {int(float(row["bbl"])): row for row in csv.DictReader(f)}
    if links.keys() != current.keys() or not 35000 < len(lots) < 100000:
        raise ValueError("Incomplete PLUTO join or mismatched footprint snapshots")
    groups = defaultdict(list)
    for ident, row in links.items():
        key = int(row["mappluto_bbl"] or 0)
        if key not in lots:
            key = int(row["base_bbl"] or 0)
        if key in lots:
            groups[key].append(ident)
    result = {}
    for key, buildings in groups.items():
        row = lots[key]
        use = int(row["landuse"] or 0)
        units = int(row["unitsres"] or 0)
        retail = int(row["retailarea"] or 0)
        commercial = int(row["comarea"] or 0)
        if not use:
            continue
        home = use in (1, 2, 3) and units > 0 and not retail
        for ident in buildings:
            result[ident] = home
        # The City reports square feet of shops for the lot as a whole.
        # In a mixed residential complex with only retail and apartments,
        # allocate shops to the largest ground floors first. This can
        # leave the smaller apartment wings on side streets residential.
        if (
            use == 4
            and units > 0
            and retail > 0
            and retail == commercial
            and len(buildings) > 1
        ):
            spaces = []
            for ident in buildings:
                ring = geo.from_geojson(json.dumps(current[ident]["geometry"]))
                area = geo.transform(ring, STATE.transform, interleaved=False).area
                spaces.append((round(area), ident))
            for area, ident in sorted(spaces, reverse=True):
                result[ident] = retail <= 0
                retail -= 0.8 * area
    print(
        "PLUTO",
        Counter(row["version"] for row in lots.values()),
        Counter(result.values()),
    )
    return result


def refresh_eras(rows, path, links, pluto, write=False):
    # The weekly layer retires changed IDs and supplies construction
    # periods and PLUTO keys. Freeze that decision as one
    # character per source solid, so ordinary rebuilds use no live layer.
    current = json.loads(path.read_text())["features"]
    if not 40000 <= len(current) < 100000:
        raise ValueError("Incomplete Manhattan census")
    data = {int(x["properties"]["doitt_id"]): x for x in current}
    uses = lot_uses(data, links, pluto)
    codes = []
    why = Counter()
    for j in range(0, len(rows), 2048):
        group = rows[j : j + 2048]
        parts, z, start = faces([r[-1] for r in group])
        for i, (ident, bin_id, _, _) in enumerate(group):
            feat = data.get(ident)

            def omit(reason):
                why[reason] += 1
                codes.append("X")

            if not feat:
                omit("retired")
                continue
            props = feat["properties"]
            year = int(props.get("construction_year") or 0)
            if year > 2014 or props.get("last_status_type") in (
                "Marked for Demolition",
                "Marked for Construction",
            ):
                omit("recent")
                continue
            if int(props["bin"]) != bin_id:
                omit("changed BIN")
                continue
            a, b = start[i : i + 2]
            if b - a < 2:
                omit("empty")
                continue
            foot = parts[a + np.argmin(z[a:b])]
            shape = geo.transform(
                geo.from_geojson(json.dumps(feat["geometry"])),
                STATE.transform,
                interleaved=False,
            )
            if not shape.is_valid:
                shape = geo.make_valid(shape)
            if foot.intersection(shape).area < 0.72 * max(shape.area, foot.area):
                omit("changed outline")
                continue
            h = float(props.get("height_roof") or 0) * FEET
            height = np.ptp(z[a:b]) * FEET
            if h > 0 and abs(h - height) > max(13, 0.35 * height):
                omit("changed height")
                continue
            if year < 1600:
                era = "?"
            elif year < 1916:
                era = "B"
            elif year < 1946:
                era = "A"
            elif year < 1975:
                era = "D"
            elif year < 2000:
                era = "M"
            else:
                era = "C"
            if ident in uses:
                alphabet = RESIDENTIAL if uses[ident] else OTHER
                era = alphabet[CODES.index(era)]
            codes.append(era)
    digest = hashlib.sha256(path.read_bytes()).hexdigest()
    lines = [
        "# NYC Open Data 5zhs-2jue, source SHA-256 " + digest,
        "# NYC Open Data 5zhs-2jue lot links SHA-256 "
        + hashlib.sha256(links.read_bytes()).hexdigest(),
        "# NYC Open Data 64uk-42ks PLUTO SHA-256 "
        + hashlib.sha256(pluto.read_bytes()).hexdigest(),
        "# Sorted by DOITT_ID, BIN, SOURCE_ID. X retires the parcel, ? is unknown.",
        "# Construction years B <1916, A 1916-45, D 1946-74, M 1975-99, C 2000-14.",
        "# In order ?BADMC = no lot class, rbadmc = residential, 123456 = other or mixed.",
    ]
    for i in range(0, len(rows), 100):
        lines.append(f"{rows[i][0]:7} {''.join(codes[i : i + 100])}")
    print("Era census", Counter(codes), why)
    out = ERAS if write else CACHE / "preview.txt"
    out.write_text("\n".join(lines) + "\n")
    if not write and out.read_bytes() != ERAS.read_bytes():
        raise ValueError(
            f"Current footprint census changed. Review {out} before refreshing"
        )


def census(rows):
    codes = []
    for line in ERAS.read_text().splitlines():
        if line.startswith("#"):
            continue
        ident, band = line.split()
        if rows[len(codes)][0] != int(ident):
            raise ValueError("Mismatched era table")
        for token in band:
            if token in CODES:
                codes.append(CODES.index(token))
            elif token in RESIDENTIAL:
                codes.append(8 + RESIDENTIAL.index(token))
            else:
                codes.append(16 + OTHER.index(token))
    if len(codes) != len(rows):
        raise ValueError("Truncated era table")
    return codes


def flat_faces(parts):
    # A courtyard appears as another loop at the same elevation, with
    # the same orientation as the exterior. Reconstruct its parity.
    if len(parts) == 1:
        return parts[0]
    lines = geo.get_exterior_ring(geo.get_parts(parts)).tolist()
    return geo.build_area(
        geo.MultiLineString([a for a in lines if a and not a.is_empty])
    )


def polygons(g):
    if g.geom_type == "Polygon":
        if not g.is_empty:
            yield g
    elif g.geom_type in ("MultiPolygon", "GeometryCollection"):
        for p in g.geoms:
            yield from polygons(p)


def significant(shape):
    return shape.area >= 5 and shape.length < 2.65 * shape.area


def contours(parts, z):
    # Model heights are US survey feet. Work in local metres throughout.
    heights = np.rint((z - z.min()) * (10 * FEET)).astype(int)
    top = heights.max()
    if not 27 <= top <= 5500:
        return []
    solid = heights == 0
    ground = flat_faces(parts[solid])
    if ground.geom_type != "Polygon" or ground.area < 18:
        return []
    if len(parts) == 2:
        return [(0, top, ground)]
    # Fuse near-coplanar terraces. This also groups sloping roofs and
    # keeps short utility parapets from slicing whole towers into bands.
    groups = []
    for h in np.unique(heights)[::-1]:
        if h < 25:
            break
        group = flat_faces(parts[heights == h])
        if group.area < 2:
            continue
        if groups and groups[-1][0] - h <= 17:
            groups[-1][1].append(group)
        else:
            groups.append((h, [group]))
    if not groups:
        return []
    # Each storey is supported by the union of all roof faces above it.
    # Make disconnected wings independent when they stop sharing a base.
    levels = []
    above = None
    for h, patches in groups:
        cap = geo.union_all(
            patches if above is None else [above, *patches], grid_size=0.02
        )
        if cap.area < 5:
            continue
        if above is not None and cap.area - above.area < max(3.0, 0.02 * cap.area):
            continue
        levels.append((h, cap))
        above = cap
    if not levels:
        return []
    levels.reverse()
    result = []

    def terrace(foot, bot, k, depth):
        area = foot.area
        while k + 1 < len(levels) and depth < 48:
            height = levels[k][0]
            upper = foot.intersection(levels[k + 1][1], grid_size=0.02)
            roofs = [p for p in polygons(upper) if significant(p)]
            visible = sum(p.area for p in roofs)
            if visible < 5:
                break
            if visible > area * 0.974:
                k += 1
                continue
            result.append((bot, height, foot))
            for p in roofs:
                terrace(p, height, k + 1, depth + 1)
            return
        result.append((bot, levels[k][0], foot))

    terrace(ground, 0, 0, 0)
    return result


def outline(part):
    for radius in (0.17, 0.32, 0.65, 1.25, 2.5):
        p = part.simplify(radius)
        if geo.get_num_coordinates(p) <= 100:
            if abs(p.area - part.area) > 0.025 * part.area:
                finer = part.simplify(0.65 * radius)
                if geo.get_num_coordinates(finer) <= 100:
                    p = finer
            break
    if geo.get_num_coordinates(p) > 120 or not p.is_valid:
        return None
    # Clockwise in geographic space, positive area on a south-down tile.
    p = geo.orient_polygons(p, exterior_cw=True)
    xy = geo.get_coordinates(p)
    ends = np.cumsum(geo.get_num_coordinates(geo.get_rings(p)))[:-1]
    lon, lat = WGS.transform(xy[:, 0] / FEET, xy[:, 1] / FEET)
    u = (lon / 360 + 0.5) * COUNT
    v = (0.5 - np.arcsinh(np.tan(np.deg2rad(lat))) / math.tau) * COUNT
    points = np.rint(np.column_stack((u, v)) * SCALE).astype(np.int64)
    # Rounding a narrow light well can make it touch the outer wall. Heal
    # such contacts here, before triangulation and distant tower fitting.
    rings = [ring[:-1] for ring in np.split(points, ends)]
    contour = geo.Polygon(rings[0], rings[1:])
    if contour.is_valid and contour.minimum_clearance > 0.001:
        return rings
    fixed = geo.set_precision(geo.buffer(contour, 0), 1)
    if fixed.is_empty or fixed.geom_type != "Polygon" or fixed.minimum_clearance < 1.5:
        # Open a small separation around a light well before capping.
        fixed = geo.set_precision(geo.buffer(contour, 1, join_style="mitre"), 1)
    if (
        fixed.geom_type != "Polygon"
        or fixed.is_empty
        or abs(fixed.area - contour.area) > 0.04 * contour.area
        or geo.get_num_coordinates(fixed) > 120
    ):
        return None
    fixed = geo.orient_polygons(fixed, exterior_cw=False)
    return [geo.get_coordinates(r)[:-1].astype(np.int64) for r in geo.get_rings(fixed)]


def equipment(stages, center):
    """Find a clear patch of the bottom roof after cutting out higher wings."""
    _, eave, rings = stages[0]
    empty = bytes(5)
    if eave < 45 or eave >= 2450:
        return empty

    def deck(paths):
        return geo.Polygon(paths[0] - center, [path - center for path in paths[1:]])

    # 3.76 cm per coordinate in Manhattan. Keep a conservative clearance
    # for centre quantization and the slight north-south change of scale.
    try:
        roof = deck(rings)
        if not roof.is_valid or roof.area < 52000:
            return empty
        raised = [deck(r) for low, _, r in stages[1:] if low == eave]
        if not raised or any(not p.is_valid for p in raised):
            return empty
        cap = geo.difference(roof, geo.union_all(raised))
        if cap.area < 30000:
            return empty
        disc = geo.maximum_inscribed_circle(cap, tolerance=5)
        if disc.is_empty or disc.length < 61:
            return empty
        x, y = disc.coords[0]
        radius = min(135, int((disc.length - 2) * 0.350))
        return struct.pack("<hhB", round(x), round(y), radius)
    except geo.errors.GEOSException:
        return empty


def skyline(stages, ident, era, owner, apex, groups):
    """Fit one main shaft and, where useful, a second cap or podium.

    Orient by the same wall as the full mesh. Minimise the integrated
    displacement of all four sides over the building height. A weighted
    median makes a narrow stair enclosure a poor fit for the whole roof.
    """
    parent = np.array(owner) // 2
    tiles = COUNT // 2
    step = math.tau / tiles
    lat = math.atan(math.sinh((tiles / 2 - parent[1] - 0.5) * step))
    metre = 6371000 * step * math.cos(lat) / (2 * SCALE)
    center = (parent * 2 + 1) * SCALE
    shell = stages[0][2][0]
    walls = np.roll(shell, -1, axis=0) - shell
    u, v = walls[np.argmax(np.sum(walls * walls, axis=1))]
    if not (u or v):
        return
    angle = round(10000 * math.atan2(v, u))
    frame = np.array([[u, -v], [v, u]]) / math.hypot(u, v)
    bounds = []
    for low, high, rings in stages:
        xy = (rings[0] - center) @ frame * metre
        bounds.append((low, high, xy.min(axis=0), xy.max(axis=0)))

    # Several wings can coexist at one height. Fit their joint envelope.
    levels = sorted({z for lo, hi, _, _ in bounds for z in (lo, hi)})
    boxes = []
    for h in levels[:-1]:
        active = [(a, b) for lo, hi, a, b in bounds if lo <= h < hi]
        if not active:
            return
        a, b = zip(*active)
        boxes.append(np.r_[np.min(a, axis=0), np.max(b, axis=0)])
    sides = np.asarray(boxes)
    weights = np.diff(levels)
    axis = (sides[0, :2] + sides[0, 2:]) * 0.5 @ frame.T
    # Parent quadrant must follow the near page owner, even for a
    # skewed footprint whose oriented centre lies across a tile seam.
    anchor = np.where(
        np.array(owner) % 2 == 0, np.minimum(axis, -0.1), np.maximum(axis, 0.1)
    )
    fields = (ident, era, *np.rint(anchor * 10).astype(int), angle)
    header = struct.pack("<IBhhh", *fields)

    def fit(i, j):
        w = weights[i:j]
        b = sides[i:j]
        order = b.argsort(axis=0, kind="stable")
        mid = (np.cumsum(w[order], axis=0) * 2 >= sum(w)).argmax(axis=0)
        median = b[order[mid, np.arange(4)], np.arange(4)]
        cost = float(w @ np.abs(b - median).sum(axis=1)) * 0.1
        pos = (median[:2] + median[2:]) * 0.5 @ frame.T
        half = np.maximum(1, (median[2:] - median[:2]) * 0.5)
        dims = np.rint(np.r_[pos, half] * 10).astype(int)
        return cost, struct.pack("<hhHHH", *dims, levels[j])

    end = len(sides)
    cost, main = fit(0, end)
    gain = 0
    best = b""
    for i in range(1, end):
        if levels[i] < 90 or apex - levels[i] < 105:
            continue
        a, first = fit(0, i)
        b, second = fit(i, end)
        if cost - a - b > gain:
            gain = cost - a - b
            best = first + second
    groups[tuple(parent)].append((gain, ident, header, main, best))


def proxies(groups):
    # Leave at least a quarter of the block budget for the surrounding
    # lower-rise map. Keep complete towers together in the packed stream.
    for parent, entries in groups.items():
        if len(entries) > 1536:
            raise ValueError("Skyline page too dense")
        out = bytearray()
        for i, (gain, _, header, main, pair) in enumerate(
            sorted(entries, reverse=True)
        ):
            split = i + len(entries) < 1536 and gain > 155
            out += header + bytes((2 if split else 1,)) + (pair if split else main)
        yield (13, *parent), out


def encode(stages, ident, era, pages, count, groups):
    if not stages or len(stages) > 60:
        count["empty"] += 1
        return
    stages = [(low, high, outline(p)) for low, high, p in stages]
    if any(rings is None or len(rings) > 16 for _, _, rings in stages):
        count["complex"] += 1
        return
    xy = stages[0][2][0]
    minimum = xy.min(axis=0)
    maximum = xy.max(axis=0)
    owner = tuple((minimum + maximum) // (2 * SCALE))
    apex = max(high for _, high, _ in stages)
    # Keep a small apron of contact prints on neighbouring pages. Even
    # footprints crossing tile boundaries have only one geometry owner.
    apron = SCALE // 64
    x0, y0 = (minimum - apron) // SCALE
    x1, y1 = (maximum + apron) // SCALE
    for x in range(x0, x1 + 1):
        for y in range(y0, y1 + 1):
            key = (x, y)
            center = np.array(key) * SCALE + SCALE // 2
            if np.max(np.abs(xy - center)) > 32767:
                if key == owner:
                    count["oversize"] += 1
                    return
                continue
            owner_page = key == owner
            n = len(stages) if owner_page else 0
            b = pages[key]
            b += struct.pack("<IBBH", ident, era, n, apex)
            if n > 1:
                b += equipment(stages, center)
            for low, high, rings in stages[: n or 1]:
                b += struct.pack("<HHB", low, high, len(rings))
                for ring in rings:
                    b += (
                        struct.pack("B", len(ring))
                        + (ring - center).astype("<i2").tobytes()
                    )
                    if owner_page:
                        count["points"] += len(ring) + (0 if ring is rings[0] else 3)
    if apex >= 600:
        skyline(stages, ident, era, owner, apex, groups)
    count["lots"] += 1
    count["tall"] += int(apex >= 1000)
    count["stepped"] += int(len(stages) > 1)
    count["layers"] += len(stages)


def street_trees(path):
    """Use the measured trunk and broad species group. Infer crown height."""
    if hashlib.sha256(path.read_bytes()).hexdigest() != TREE_DIGEST:
        raise ValueError("Unexpected 2015 Street Tree Census digest")
    crowns = defaultdict(bytearray)
    with path.open(encoding="utf-8", newline="") as f:
        for r in csv.DictReader(f):
            d = int(r["tree_dbh"])
            if not 1 <= d <= 64:
                continue
            genus = r["spc_latin"].split(" ")[0]
            # Rough fit to the median height of dispersed LiDAR returns
            # near the Park. Young trees often lie beneath older crowns.
            height = 2.4 + 24 * (1 - math.exp(-d / 20))
            key = (int(r["tree_id"]) * 2654435761) & 0xFFFFFFFF
            if genus in {"Malus", "Prunus", "Crataegus"}:
                height = min(height, 8.4)
            elif genus in {"Pyrus", "Syringa", "Cercis"}:
                height = min(height, 12.8)
            height = round(4 * height * (0.93 + 0.14 * key / (2**32)))
            radius = min(63, round(d * 1.27))
            # Forms are the same branch families as the other urban pages.
            form = (key >> 17) & 7
            if genus in {"Pinus", "Picea", "Tsuga", "Abies", "Juniperus"}:
                form = 8 + (form & 3)
            elif genus in {"Ginkgo", "Pyrus", "Robinia"}:
                form = 1 if form < 4 else 4
            elif genus in {"Ulmus", "Platanus", "Gleditsia"}:
                form = 3 if form < 4 else 7
            x = (float(r["longitude"]) / 360 + 0.5) * COUNT
            y = (
                0.5
                - math.asinh(math.tan(math.radians(float(r["latitude"])))) / math.tau
            ) * COUNT
            a, b = math.floor(x), math.floor(y)
            crowns[a, b] += struct.pack(
                "<HHBBB",
                int((x - a) * 65536),
                int((y - b) * 65536),
                height,
                radius,
                form,
            )
    print("Street tree candidates", sum(len(c) // 7 for c in crowns.values()))
    return crowns


def bake(rows, eras, crowns):
    counts = Counter()
    pages = defaultdict(bytearray)
    groups = defaultdict(list)
    records = [(i, r[-1]) for i, r in enumerate(rows) if eras[i]]
    for j in range(0, len(records), 2048):
        group = records[j : j + 2048]
        parts, z, start = faces([w for _, w in group])
        parts = geo.set_precision(geo.transform(parts, lambda xy: xy * FEET), 0.02)
        for k, (idx, _) in enumerate(group):
            a, b = start[k : k + 2]
            try:
                profile = contours(parts[a:b], z[a:b])
            except geo.errors.GEOSException:
                # A few multi-patch roofs have inconsistent rings. Leave
                # their normal vector layer intact, including all wings.
                counts["topology"] += 1
                continue
            encode(profile, idx + 1, eras[idx], pages, counts, groups)
        print(min(j + 2048, len(records)), dict(counts), flush=True)
    for key in sorted(set(pages) | set(crowns)):
        trees = crowns[key]
        pages[key] = struct.pack("<H", len(trees) // 7) + trees + pages[key]
    pages = {(14, *k): v for k, v in pages.items()}
    pages.update(proxies(groups))
    print("Distant towers", sum(map(len, groups.values())))
    body = b"".join(
        struct.pack("<BHHI", *key, len(data)) + data
        for key, data in sorted(pages.items())
    )
    h = 2166136261
    for x in body:
        h = (h ^ x) * 16777619 & 0xFFFFFFFF
    print(
        "pages",
        len(pages),
        "bytes",
        len(body),
        "largest",
        max(len(x) for x in pages.values()),
    )
    return struct.pack("<4sIII", b"FMS2", len(pages), len(body), h) + body


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--refresh-eras", action="store_true")
    cmd = parser.parse_args()
    model = CACHE / ARCHIVE
    if not cmd.offline:
        download(model, URL)
    if hashlib.sha256(model.read_bytes()).hexdigest() != DIGEST:
        raise ValueError("Bad city archive")
    rows = city(model)
    if cmd.refresh_eras:
        current = CACHE / "manhattan.geojson"
        links = CACHE / "manhattan-lots.csv"
        pluto = CACHE / "pluto.csv"
        if not cmd.offline:
            download(
                current,
                CURRENT,
                [
                    "$select=the_geom,bin,doitt_id,construction_year,feature_code,ground_elevation,height_roof,last_status_type",
                    "$where=bin between 1000000 and 1999999",
                    "$limit=100000",
                    "$order=doitt_id",
                ],
            )
            download(
                links,
                CURRENT.replace(".geojson", ".csv"),
                [
                    "$select=doitt_id,mappluto_bbl,base_bbl",
                    "$where=bin between 1000000 and 1999999",
                    "$limit=100000",
                    "$order=doitt_id",
                ],
            )
            download(
                pluto,
                PLUTO,
                [
                    "$select=bbl,landuse,unitsres,comarea,retailarea,version",
                    "$where=borough='MN'",
                    "$limit=100000",
                    "$order=bbl",
                ],
            )
        refresh_eras(rows, current, links, pluto, not cmd.verify)
    trees = CACHE / "street-trees.csv"
    if not cmd.offline:
        download(
            trees,
            TREES,
            [
                "$select=tree_id,latitude,longitude,tree_dbh,spc_latin",
                "$where=boroname='Manhattan' and status='Alive'",
                "$limit=100000",
                "$order=tree_id",
            ],
        )
    data = bake(rows, census(rows), street_trees(trees))
    if cmd.verify:
        if data != OUTPUT.read_bytes():
            raise ValueError("Survey does not match installed file")
    else:
        tmp = OUTPUT.with_suffix(".tmp")
        tmp.write_bytes(data)
        tmp.replace(OUTPUT)
    print(hashlib.sha256(data).hexdigest(), OUTPUT)


if __name__ == "__main__":
    main()
