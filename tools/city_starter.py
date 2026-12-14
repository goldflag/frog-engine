#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow>=11,<14"]
# ///
"""Save a small demonstration area for an offline flight. Live exploration uses the same tile format."""

import argparse
import gzip
import json
import math
import subprocess
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import starter

VECTOR = starter.OUTPUT.parent / "vectors"
PLANET = "https://tiles.openfreemap.org/planet"
USER_AGENT = "FrogEngineCityStarter/0.5 (https://github.com/goldflag/frog-engine)"
# Locations along the camera routes. Margins represent intended viewing distance in metres.
COASTS = {
    "napali": [
        (22.17533,-159.66287),(22.1689,-159.674),(22.1604,-159.687),
        (22.1686,-159.692),(22.1852,-159.657),(22.1873,-159.638),(22.1813,-159.628),
        (22.1654,-159.638),(22.1641,-159.652),(22.1938,-159.616),
        (22.2049,-159.603),(22.21788,-159.58693),
    ],
    "exuma": [(24.194, -76.457), (24.158, -76.431)],
    "whitsunday": [(-20.234, 149.022), (-20.257, 149.015)],
    "southend": [(51.5082, .78246), (51.5344, .7171)],
}
# Compact street and roofline examples are individually selectable.
NEIGHBOURHOODS = {
    "headingley": [(53.8157, -1.5698)],
    "bath": [(51.400523, -2.344699)],
    "florence": [(43.77187, 11.25386)],
    "somerville": [(42.38081, -71.10833)],
    "hachioji": [(35.660011, 139.316575)],
}
CITIES = {
    **COASTS,
    **NEIGHBOURHOODS,
    "ksfo": [(37.6155,-122.3788),(37.6135,-122.3572),(37.6287,-122.3934)],
    "rjtt": [(35.55,139.779),(35.54,139.805),(35.527,139.811),(35.563,139.785)],
    "milan": [(45.485, 9.161), (45.485, 9.192), (45.463, 9.191)],
    "manhattan": [
        (40.7087, -74.013),
        (40.732, -74.003),
        (40.7484, -73.9857),
        (40.764, -73.975),
    ],
    "london": [(51.501, -0.1246), (51.510, -0.096), (51.514, -0.080), (51.504, -0.075)],
    "paris": [(48.8583, 2.2945), (48.865, 2.318), (48.858, 2.337), (48.853, 2.35)],
    "tokyo": [
        (35.6896, 139.692),
        (35.681, 139.705),
        (35.661, 139.70),
        (35.659, 139.744),
        (35.681, 139.766),
    ],
}


def window(route, zoom, margin):
    """Distance from the route anchors to the nearest point on a square."""
    keys = set()
    for lat, lon in route:
        x, y = starter.xy(lat, lon, zoom)
        span = math.tau * 6371000 * math.cos(math.radians(lat)) / (1 << zoom)
        reach = margin / span
        for i in range(math.floor(x - reach), math.floor(x + reach) + 1):
            for j in range(math.floor(y - reach), math.floor(y + reach) + 1):
                if (
                    math.hypot(
                        max(0, abs(i + 0.5 - x) - 0.5), max(0, abs(j + 0.5 - y) - 0.5)
                    )
                    <= reach
                ):
                    keys.add((zoom, i % (1 << zoom), j))
    return keys


def selection(city):
    route = CITIES[city]
    if city in NEIGHBOURHOODS:
        vectors = window(route, 14, 1200) | window(route, 13, 1650)
        photos = set()
        for zoom in range(6, 16):
            photos.update(window(route, zoom, max(580, min(3200, 1800 * 2 ** (13 - zoom)))))
        return sorted(vectors), sorted(photos)
    compact = city in COASTS or city in ("ksfo", "rjtt")
    vectors = window(route, 14, 2400 if compact else 4000) | window(route, 13, 6700 if compact else 11100)
    photos = set()
    for z, m in [
        (6, 35000),
        (7, 40000),
        (8, 46000),
        (9, 40000),
        (10, 26000),
        (11, 14500),
        (12, 9600),
        (13, 6100),
        (14, 3200),
        (15, 1150),
    ]:
        photos.update(window(route, z, m))
    return sorted(vectors), sorted(photos)


def get(url, compressed=False):
    cmd = [
        "curl",
        "--fail",
        "--silent",
        "--show-error",
        "--connect-timeout",
        "6",
        "--max-time",
        "25",
        "--max-filesize",
        "4194304",
        "--user-agent",
        USER_AGENT,
    ]
    if compressed:
        cmd += ["--header", "Accept-Encoding: gzip"]
    return subprocess.check_output([*cmd, url])


def inspect(payload):
    data = gzip.decompress(payload) if payload[:2] == b"\x1f\x8b" else payload
    if len(data) > 16 * 1024 * 1024 or not data.startswith(b"\x1a"):
        raise ValueError("Unexpected vector response")


def vector(key, template, remaining):
    z, x, y = key
    path = VECTOR / str(z) / str(x) / f"{y}.city"
    if path.is_file():
        data = path.read_bytes()
        magic, tz, tx, ty, size, reserved, digest = starter.HEADER.unpack_from(data)
        body = data[starter.HEADER.size :]
        if (
            magic != b"FV01"
            or (tz, tx, ty) != key
            or len(body) != size
            or reserved
            or starter.checksum(body) != digest
        ):
            raise ValueError(f"Bad vector tile {path}")
        inspect(body)
        return len(body), False
    if not template:
        raise FileNotFoundError(path)
    url = template.format(z=z, x=x, y=y)
    if not url.startswith(PLANET + "/"):
        raise ValueError("Unexpected OpenFreeMap source")
    raw = get(url, True)
    inspect(raw)
    body = (
        raw if raw[:2] == b"\x1f\x8b" else gzip.compress(raw, compresslevel=4, mtime=0)
    )
    if len(raw) > remaining:
        raise ValueError("This offline area exceeds the download limit")
    header = starter.HEADER.pack(b"FV01", z, x, y, len(body), 0, starter.checksum(body))
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as out:
        out.write(header)
        out.write(body)
    Path(out.name).replace(path)
    return len(raw), True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("city", choices=sorted(CITIES))
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    vectors, photos = selection(args.city)
    print(
        args.city,
        len(vectors),
        "vector tiles and",
        len(photos),
        "terrain pairs",
        flush=True,
    )
    if args.list:
        return
    if len(vectors) > 3000:
        raise ValueError("Select a smaller demonstration area")
    template = None if args.verify else json.loads(get(PLANET))["tiles"][0]
    size = downloaded = 0
    for i, key in enumerate(vectors):
        n, fresh = vector(key, template, 50_000_000 - size)
        size += n
        downloaded += fresh
        if (i + 1) % 12 == 0:
            print(i + 1, "vectors read", flush=True)
    print(f"Vector map {size / 1e6:.2f} MB, {downloaded} new", flush=True)
    with ThreadPoolExecutor(max_workers=2) as pool:
        total = 0
        for i, (n, _) in enumerate(
            pool.map(lambda k: starter.prepare(k, args.verify), photos), 1
        ):
            total += n
            if i % 40 == 0:
                print(i, "terrain pairs read", flush=True)
    print(f"Verified {args.city}, {total / 1e6:.2f} MB of terrain", flush=True)


if __name__ == "__main__":
    main()
