#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["mapbox-vector-tile>=2.2,<3", "numpy>=2,<3", "shapely>=2,<3", "pillow>=11,<14", "scipy>=1.15,<2", "tifffile>=2025.1"]
# ///
"""Project the Bay surface's street vectors into a shared CPU/GPU spatial index."""

import argparse
import gzip
import hashlib
import itertools
import json
import math
import subprocess
from collections import defaultdict
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import shapely
from landcover import CHARTS, DEG, HALF_WIDTH, OSM, ROOT, SIDE
from mapbox_vector_tile import decode
from mapbox_vector_tile.Mapbox import vector_tile_pb2

CACHE = ROOT / ".build/bay-streets"
TARGET = ROOT / "data/bay.streets.bin"
MAGIC = int.from_bytes(b"BST1", "little")
LABELS = int.from_bytes(b"NAM1", "little")
CELLS, BLOCK, PITCH = 1024, 16, 24
MAX_BYTES = 8 * 1024 * 1024
LAT, LON = CHARTS["bay"]
PARALLEL = DEG * math.cos(math.radians(LAT))
CLASS = (
    "service",
    "minor",
    "tertiary",
    "secondary",
    "primary",
    "trunk",
    "motorway",
    "track",
    "busway",
    "rail",
    "transit",
)
STROKE = [HALF_WIDTH[name] for name in CLASS]
assert len(CLASS) == len(HALF_WIDTH) and PITCH * CELLS == SIDE


def tiles():
    """Use the same z14 bounds as the road raster, with true latitude at each row."""

    def y(lat):
        return (0.5 - math.asinh(math.tan(math.radians(lat))) / math.tau) * 16384

    def x(lon):
        return (0.5 + lon / 360) * 16384

    rows = range(
        math.floor(y(LAT + SIDE / (2 * DEG))), math.floor(y(LAT - SIDE / (2 * DEG))) + 1
    )
    cols = range(
        math.floor(x(LON - SIDE / (2 * PARALLEL))),
        math.floor(x(LON + SIDE / (2 * PARALLEL))) + 1,
    )
    return itertools.product(cols, rows)


def read_tile(path, url, offline):
    if path.is_file():
        return path.read_bytes()
    if offline:
        raise ValueError(f"Offline cache missing {path}")
    if not url.startswith("https://tiles.openfreemap.org/") and url != OSM:
        raise ValueError("Unexpected street tile host")
    path.parent.mkdir(exist_ok=True, parents=True)
    data = subprocess.check_output(
        ["curl", "-fsSL", "--max-time", "35", "--retry", "3", url]
    )
    tmp = path.with_suffix(".part")
    tmp.write_bytes(data)
    tmp.replace(path)
    return data


def transport(payload):
    """Read the street and label lines from the same map revision."""
    if payload.startswith(b"\x1f\x8b"):
        payload = gzip.decompress(payload)
    tile = vector_tile_pb2.tile()
    tile.ParseFromString(payload)
    slim = vector_tile_pb2.tile()
    for layer in tile.layers:
        if layer.name in ("transportation", "transportation_name"):
            slim.layers.add().CopyFrom(layer)
    return decode(slim.SerializeToString(), default_options={"y_coord_down": True})


def project(x, y):
    lon = 360 * (x / 16384 - 0.5)
    lat = math.degrees(math.atan(math.sinh(math.tau * (0.5 - y / 16384))))
    return (lon - LON) * PARALLEL, (LAT - lat) * DEG


def clip(a, b, side):
    # Vector tiles have an apron. Clip at their true edges so a line isn't
    # seen twice, changing the width or creating false junctions at seams.
    left, right = 0.0, 1.0
    for p, q in zip(a, b):
        if p == q:
            if p < 0 or p >= side:
                return None
        else:
            t = -p / (q - p)
            u = (side - p) / (q - p)
            left = max(left, min(t, u))
            right = min(right, max(t, u))
    if left < right:
        return left, right
    return None


def mix(a, b, t):
    return a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t


def snap(p):
    return round(32 * p[0]) / 32, round(32 * p[1]) / 32


SUFFIX = {
    "STREET": "ST",
    "AVENUE": "AVE",
    "BOULEVARD": "BLVD",
    "ROAD": "RD",
    "WAY": "WAY",
    "COURT": "CT",
    "PLACE": "PL",
    "LANE": "LN",
    "DRIVE": "DR",
    "TERRACE": "TER",
    "CIRCLE": "CIR",
    "PARKWAY": "PKWY",
    "ALLEY": "ALY",
}


def name_lines(layer, tx, ty):
    """Keep only complete labels supported by the existing glyph atlas."""
    side = layer["extent"]
    for feature in layer["features"]:
        props = feature["properties"]
        name = props.get("name", "")
        kind = props.get("class")
        if (
            not name
            or not name.isascii()
            or kind not in CLASS[1:5]
            or props.get("brunnel") in ("tunnel", "bridge")
            or props.get("layer", 0) < 0
        ):
            continue
        parts = name.upper().split()
        if not parts:
            continue
        parts[-1] = SUFFIX.get(parts[-1], parts[-1])
        text = " ".join(parts)
        if len(text) > 19 or not text.isprintable():
            continue
        geometry = feature["geometry"]
        if geometry["type"] not in ("LineString", "MultiLineString"):
            continue
        paths = geometry["coordinates"]
        if geometry["type"] == "LineString":
            paths = [paths]
        for path in paths:
            points = (project(tx + x / side, ty + y / side) for x, y in path)
            for a, b in itertools.pairwise(points):
                if math.dist(a, b) > 0.5:
                    yield a, b, CLASS.index(kind), text


@dataclass(slots=True)
class Segment:
    a: tuple[float, float]
    b: tuple[float, float]
    kind: int
    phase: float
    seed: int
    one_way: bool
    closed: bool

    @property
    def street(self):
        return 1 <= self.kind <= 5 and not self.closed

    def part(self, start, end, advance):
        return Segment(
            start,
            end,
            self.kind,
            self.phase + advance,
            self.seed,
            self.one_way,
            self.closed,
        )


def read_map(cache, offline):
    template = json.loads(read_tile(cache / "planet.json", OSM, offline))["tiles"][0]
    digest = hashlib.sha256()
    roads = {}
    labels = []
    for tx, ty in tiles():
        path = cache / "maps" / str(tx) / f"{ty}.pbf"
        raw = read_tile(path, template.format(z=14, x=tx, y=ty), offline)
        digest.update(hashlib.sha256(raw).digest())
        layers = transport(raw)
        if "transportation_name" in layers:
            labels.extend(name_lines(layers["transportation_name"], tx, ty))
        layer = layers.get("transportation")
        if not layer:
            continue
        size = layer["extent"]
        for feature in layer["features"]:
            attrs = feature["properties"]
            kind = attrs.get("class")
            if (
                kind not in CLASS
                or attrs.get("brunnel") in ("tunnel", "bridge")
                or attrs.get("layer", 0) < 0
            ):
                continue
            level = CLASS.index(kind)
            one_way = attrs.get("oneway", 0)
            closed = attrs.get("access") in ("no", "private")
            geometry = feature["geometry"]
            if geometry["type"] not in ("LineString", "MultiLineString"):
                continue
            paths = geometry["coordinates"]
            if geometry["type"] == "LineString":
                paths = [paths]
            seed = ((feature["id"] * 0x9E3779B9) >> 16) & 65535
            for path in paths:
                phase = 0.0
                if one_way == -1:
                    path.reverse()
                for a, b in itertools.pairwise(path):
                    p = project(tx + a[0] / size, ty + a[1] / size)
                    q = project(tx + b[0] / size, ty + b[1] / size)
                    length = math.dist(p, q)
                    done = phase
                    phase += length
                    span = clip(a, b, size)
                    if span is None:
                        continue
                    left, right = span
                    # Store the displacement in signed 16-bit units of 1/32 m.
                    pieces = max(1, math.ceil(length * (right - left) / 990))
                    for k in range(pieces):
                        u = left + (right - left) * k / pieces
                        v = left + (right - left) * (k + 1) / pieces
                        begin = snap(mix(p, q, u))
                        end = snap(mix(p, q, v))
                        if begin == end or any(
                            min(aa, bb) > SIDE / 2 + 16 or max(aa, bb) < -SIDE / 2 - 16
                            for aa, bb in zip(begin, end)
                        ):
                            continue
                        key = min(begin, end), max(begin, end), level
                        roads.setdefault(
                            key,
                            Segment(
                                begin,
                                end,
                                level,
                                done + u * length,
                                seed,
                                bool(one_way),
                                closed,
                            ),
                        )
    print(
        len(roads),
        "source segments from",
        template,
        "digest",
        digest.hexdigest(),
        flush=True,
    )
    return list(roads.values()), labels


def split_junctions(lines):
    """A junction needs at least three incident arms on actual surface streets."""
    order = np.array([i for i, s in enumerate(lines) if s.street], dtype=int)
    points = np.array([(lines[i].a, lines[i].b) for i in order])
    curves = shapely.linestrings(points)
    left, right = shapely.STRtree(curves).query(curves, predicate="intersects")
    keep = left < right
    left, right = left[keep], right[keep]
    tangent = points[:, 1] - points[:, 0]
    tangent /= np.linalg.norm(tangent, axis=1)[:, None]
    sine = abs(
        tangent[left, 0] * tangent[right, 1] - tangent[left, 1] * tangent[right, 0]
    )
    keep = sine > 0.56
    left, right = left[keep], right[keep]
    cuts = defaultdict(set)
    crossings = shapely.intersection(curves[left], curves[right])
    for a, b, (x, y) in zip(
        order[left], order[right], shapely.get_coordinates(crossings), strict=True
    ):
        point = snap((float(x), float(y)))
        cuts[a].add(point)
        cuts[b].add(point)

    output = []
    arms = defaultdict(list)
    for id_, s in enumerate(lines):
        points = [s.a]
        points.extend(sorted(cuts.get(id_, ()), key=lambda p: math.dist(p, s.a)))
        points.append(s.b)
        for a, b in itertools.pairwise(points):
            span = math.dist(a, b)
            if span < 0.03:
                continue
            if s.street:
                j = len(output)
                dx, dz = (b[0] - a[0]) / span, (b[1] - a[1]) / span
                arms[a].append((dx, dz, STROKE[s.kind], j, 0))
                arms[b].append((-dx, -dz, STROKE[s.kind], j, 1))
            output.append(s.part(a, b, math.dist(a, s.a)))

    curb = np.zeros((len(output), 2), dtype=np.uint8)
    for segments in arms.values():
        if len(segments) < 3:
            continue
        for dx, dz, _, j, endpoint in segments:
            reach = 0.0
            for ex, ez, width, _, _ in segments:
                angle = abs(dx * ez - dz * ex)
                if angle > 0.56:
                    reach = max(reach, width / angle)
            curb[j, endpoint] = round(10 * reach)
    print(
        len(output),
        "line records,",
        np.count_nonzero(curb),
        "intersection approaches",
        flush=True,
    )
    return output, curb


def match_labels(lines, labels):
    """Join simplified name lines by extent, class and direction. Adjacent
    roads can be only metres apart, so skip all ambiguous candidates."""
    if not labels:
        return np.empty(0, dtype="<u4")
    order = np.array(
        [
            i
            for i, s in enumerate(lines)
            if s.street and s.kind <= 4 and math.dist(s.a, s.b) > 2.0
        ],
        dtype=int,
    )
    roads = np.array([(lines[i].a, lines[i].b) for i in order])
    centre = roads.mean(axis=1)
    span = roads[:, 1] - roads[:, 0]
    axes = span / np.linalg.norm(span, axis=1)[:, None]
    paths = np.array([(a, b) for a, b, _, _ in labels])
    delta = paths[:, 1] - paths[:, 0]
    unit = delta / np.linalg.norm(delta, axis=1)[:, None]
    tree = shapely.STRtree(shapely.linestrings(paths))
    row, col = tree.query(shapely.points(centre), predicate="dwithin", distance=1.5)
    keep = np.abs(np.sum(axes[row] * unit[col], axis=1)) > 0.976
    row, col = row[keep], col[keep]
    # Check the line either side of the midpoint. At a crossing the
    # midpoint alone would happily select the transverse label.
    reach = np.minimum(np.linalg.norm(span[row], axis=1) * 0.30, 8.0)
    for sign in (-1.0, 1.0):
        at = centre[row] + axes[row] * (sign * reach[:, None])
        short = shapely.distance(shapely.points(at), tree.geometries[col]) <= 1.55
        row, col, reach = row[short], col[short], reach[short]
    matches = defaultdict(set)
    for i, j in zip(order[row], col, strict=True):
        if lines[i].kind == labels[j][2]:
            matches[i].add(labels[j][3])
    mapped = {i: next(iter(names)) for i, names in matches.items() if len(names) == 1}
    unique = sorted(set(mapped.values()))
    if not 0 < len(unique) <= 65535:
        raise ValueError("No reliable matches or too many road names")
    index = {text: i for i, text in enumerate(unique, start=1)}
    ids = np.zeros((len(lines) + 1) // 2 * 2, dtype="<u2")
    for i, text in mapped.items():
        ids[i] = index[text]
    names = np.zeros((len(unique), 20), dtype="u1")
    for i, text in enumerate(unique):
        names[i, 0] = len(text)
        names[i, 1 : 1 + len(text)] = np.frombuffer(text.encode("ascii"), dtype="u1")
    print(len(unique), "names on", len(mapped), "segments", flush=True)
    return np.concatenate(
        (
            np.asarray([LABELS, len(unique)], dtype="<u4"),
            ids.view("<u4"),
            names.ravel().view("<u4"),
        )
    )


def pack(lines, curb, labels):
    # Reserve one directory word per 384 m block. Only occupied blocks
    # store the 257 offsets for their 16 x 16 rows of candidate lists.
    count = len(lines)
    lut = np.zeros((count, 5), dtype="<u4")
    blocks = {}
    across = CELLS // BLOCK
    for i, s in enumerate(lines):
        x, z = s.a
        dx, dz = s.b[0] - x, s.b[1] - z
        half = STROKE[s.kind]
        kind = s.kind << 8 | int(s.one_way) << 12 | int(s.closed) << 13
        lut[i] = [
            round(x * 32) & 0xFFFFFFFF,
            round(z * 32) & 0xFFFFFFFF,
            (round(dx * 32) & 65535) | ((round(dz * 32) & 65535) << 16),
            (round(s.phase * 64) % (768 * 64)) << 16 | kind | round(half * 10),
            s.seed << 16 | int(curb[i, 1]) << 8 | int(curb[i, 0]),
        ]
        # San Francisco's townhouses often sit behind a paved setback
        # beyond the sidewalk. Include the entire apron in nearby queries.
        apron = half + (10.0 if 1 <= s.kind <= 4 else 5.0)
        bounds = []
        for a, b in zip(s.a, s.b):
            lo = math.floor((min(a, b) - apron + SIDE * 0.5) / PITCH)
            hi = math.floor((max(a, b) + apron + SIDE * 0.5) / PITCH)
            bounds.append(range(max(0, lo), min(CELLS, hi + 1)))
        inv = 1.0 / (dx * dx + dz * dz)
        limit = (apron + PITCH * math.sqrt(0.5)) ** 2
        for gx, gz in itertools.product(*bounds):
            u = (gx + 0.5) * PITCH - SIDE * 0.5 - x
            v = (gz + 0.5) * PITCH - SIDE * 0.5 - z
            t = max(0.0, min(1.0, (u * dx + v * dz) * inv))
            if (u - dx * t) ** 2 + (v - dz * t) ** 2 > limit:
                continue
            key = gz // BLOCK * across + gx // BLOCK
            if key not in blocks:
                blocks[key] = defaultdict(list)
            blocks[key][gz % BLOCK * BLOCK + gx % BLOCK].append(i)
    names = match_labels(lines, labels)
    start = 8 + 5 * count
    first = start + len(names)
    tables = first + across**2
    size = BLOCK * BLOCK + 1
    ids = tables + len(blocks) * size
    fixed = np.zeros(ids, dtype="<u4")
    fixed[8:start] = lut.ravel()
    fixed[start:first] = names
    pool = []
    for n, key in enumerate(sorted(blocks)):
        table = tables + n * size
        fixed[first + key] = table
        block = blocks[key]
        for k in range(size - 1):
            fixed[table + k] = ids + len(pool)
            pool.extend(block.get(k, ()))
        fixed[table + size - 1] = ids + len(pool)
    fixed[:8] = [MAGIC, ids + len(pool), count, first, tables, ids, PITCH, BLOCK]
    print(
        len(blocks),
        "pages,",
        len(pool),
        "references,",
        4 * (ids + len(pool)),
        "bytes",
        flush=True,
    )
    return np.concatenate((fixed, np.asarray(pool, dtype="<u4")))


def verify(words):
    n = len(words)
    if n < 8 or n * 4 > MAX_BYTES:
        raise ValueError("Invalid catalog length")
    magic, total, count, start, table, base, pitch, block = map(int, words[:8])
    if (
        magic != MAGIC
        or n != total
        or count < 1000
        or start < 8 + count * 5
        or table != start + (CELLS // BLOCK) ** 2
        or table >= base
        or base >= n
        or pitch != PITCH
        or block != BLOCK
    ):
        raise ValueError("Invalid catalog header")
    names = words[8 + count * 5 : start]
    if len(names):
        records = 2 + (count + 1) // 2
        if (
            len(names) < 2
            or names[0] != LABELS
            or not 0 < int(names[1]) <= 65535
            or len(names) != records + 5 * int(names[1])
        ):
            raise ValueError("Invalid road name format")
        labels = names[2:records].view("<u2")
        if np.any(labels > names[1]) or (count % 2 and labels[-1]):
            raise ValueError("Invalid road name index")
        for chars in names[records:].view("u1").reshape(-1, 20):
            size = int(chars[0])
            if (
                not 1 <= size <= 19
                or chars[1 : 1 + size].min() < 32
                or chars[1 : 1 + size].max() > 126
                or np.any(chars[1 + size :])
            ):
                raise ValueError("Invalid road name record")
    offsets = words[start:table]
    data = words[table:base].reshape(-1, BLOCK**2 + 1)
    if not np.array_equal(offsets[offsets > 0], np.arange(table, base, BLOCK**2 + 1)):
        raise ValueError("Invalid street directory")
    if data[0, 0] != base or data[-1, -1] != n or np.any(data[:-1, -1] != data[1:, 0]):
        raise ValueError("Invalid street ranges")
    if words[base:].max() >= count:
        raise ValueError("Invalid segment index")
    counts = np.diff(data, axis=1)
    if counts.max() > 256:
        raise ValueError("Overpopulated street cell")
    lines = words[8 : 8 + count * 5].reshape(-1, 5)
    half = lines[:, 3] & 255
    if (
        np.any(lines[:, 2] == 0)
        or np.any(((lines[:, 3] >> 8) & 15) >= len(CLASS))
        or np.any((half < 10) | (half > 80))
    ):
        raise ValueError("Invalid street record")
    print(
        "Candidates per occupied cell median/99th percentile/peak",
        np.percentile(counts[counts > 0], [50, 99, 100]),
    )


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--cache", type=Path, default=CACHE)
    ap.add_argument("--output", type=Path, default=TARGET)
    ap.add_argument("--offline", action="store_true")
    ap.add_argument("--verify", action="store_true")
    ap.add_argument(
        "--no-names", action="store_true", help="omit the optional name dictionary"
    )
    args = ap.parse_args()
    if args.verify:
        if args.output.stat().st_size % 4:
            raise ValueError("Truncated street catalog")
        verify(np.fromfile(args.output, "<u4"))
        return
    segments, labels = read_map(args.cache, args.offline)
    words = pack(*split_junctions(segments), [] if args.no_names else labels)
    verify(words)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    tmp = args.output.with_suffix(".part")
    words.tofile(tmp)
    tmp.replace(args.output)


if __name__ == "__main__":
    main()
