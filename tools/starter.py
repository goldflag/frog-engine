#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow>=11,<14"]
# ///
"""Prepare the Alpine descent, flight to Milan, Fuji and San Francisco for offline use."""

import argparse
import math
import struct
import subprocess
import tempfile
import time
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from io import BytesIO
from pathlib import Path

from PIL import Image

OUTPUT = Path(__file__).resolve().parents[1] / "data" / "starter"
EOX = "https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless_3857/default/g"
DEM = "https://elevation-tiles-prod.s3.amazonaws.com/terrarium"
HEADER = struct.Struct("<4s6I")
MAX_BODY = 512 * 1024


def xy(lat, lon, zoom):
    scale = 1 << zoom
    return scale * (0.5 + lon / 360), scale * (
        0.5 - math.asinh(math.tan(math.radians(lat))) / math.tau
    )


def corridor(zoom, start, finish, width_km):
    """Cover a segment plus a margin on both sides in Web Mercator tile space."""
    cell_km = math.tau * 6371 * math.cos(math.radians(46)) / (1 << zoom)
    # Include tiles whose corners intersect the footprint, even if their centres miss.
    radius = width_km / cell_km + math.sqrt(0.5)
    x0, y0 = xy(*start, zoom)
    x1, y1 = xy(*finish, zoom)
    dx, dy = x1 - x0, y1 - y0
    for x in range(int(min(x0, x1) - radius), int(max(x0, x1) + radius) + 1):
        for y in range(int(min(y0, y1) - radius), int(max(y0, y1) + radius) + 1):
            u, v = x + 0.5 - x0, y + 0.5 - y0
            t = max(0, min(1, (u * dx + v * dy) / (dx * dx + dy * dy)))
            if math.hypot(u - t * dx, v - t * dy) <= radius:
                yield zoom, x, y


def selection():
    # Overlap the southern Alpine chart, then continue a little beyond the aircraft.
    line = (46.31, 8.33), (45.30, 9.38)
    keys = set()
    for zoom, width in [(7, 100), (9, 62), (10, 40), (11, 20), (12, 6)]:
        keys.update(corridor(zoom, *line, width))
    keys.update(corridor(11, (45.78, 9.05), (46.05, 9.26), 10))  # Lake Como
    # Successive rings fill the gap between Blue Marble and the Alpine chart
    # as the ground footprint narrows during the descent from orbit.
    for z in range(6, 11):
        x, y = xy(46.55, 8.0, z)
        for dx in range(-3, 3):
            for dy in range(-3, 3):
                keys.add((z, round(x) + dx, round(y) + dy))
    # A small second site exercises global navigation and the full zoom
    # pyramid independently of the special high-resolution Swiss inset.
    for z in range(6, 14):
        x, y = xy(35.361, 138.727, z)
        radius = 1 if z < 12 else 2
        for dx in range(-radius, radius + 1):
            for dy in range(-radius, radius + 1):
                keys.add((z, int(x) + dx, int(y) + dy))
    # During the approach, the North Bay and East Bay remain in view well
    # outside the high-resolution city chart. Keep those hills on disk.
    for z in range(6, 14):
        x, y = xy(37.793, -122.433, z)
        radius = 1 if z < 9 else (2 if z < 11 else 3)
        for dx in range(-radius, radius + 1):
            for dy in range(-radius, radius + 1):
                keys.add((z, int(x) + dx, int(y) + dy))
    return sorted(keys)


def checksum(payload):
    # FNV-1a, matching the FG01 cache reader in src/tile_io.cpp.
    value = 2166136261
    for byte in payload:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value


def validate(raw, kind):
    # Solid ocean tiles on EOX's .jpg endpoint can be indexed PNGs.
    if kind == "JPEG" and raw.startswith(b"\x89PNG\r\n\x1a\n"):
        kind = "PNG"
    if not 0 < len(raw) <= MAX_BODY or (
        kind == "JPEG" and not raw.endswith(b"\xff\xd9")
    ):
        raise ValueError(f"Bad {kind} body")
    with Image.open(BytesIO(raw), formats=[kind]) as image:
        if image.size != (256, 256):
            raise ValueError(f"Unexpected {kind} size {image.size}")
        image.load()


def verify(path, key):
    size = path.stat().st_size
    if not HEADER.size < size <= HEADER.size + 2 * MAX_BODY:
        raise ValueError("Bad record length")
    data = path.read_bytes()
    magic, z, x, y, jpg, png, digest = HEADER.unpack_from(data)
    payload = data[HEADER.size :]
    if (
        magic != b"FG01"
        or (z, x, y) != key
        or jpg + png != len(payload)
        or digest != checksum(payload)
    ):
        raise ValueError("Invalid tile key, header or checksum")
    validate(payload[:jpg], "JPEG")
    validate(payload[jpg:], "PNG")
    return size


def fetch(url, kind):
    for attempt in range(3):
        try:
            raw = subprocess.check_output(
                [
                    "curl",
                    "--fail",
                    "--silent",
                    "--show-error",
                    "--location",
                    "--connect-timeout",
                    "8",
                    "--max-time",
                    "22",
                    "--max-filesize",
                    str(MAX_BODY),
                    "--user-agent",
                    "FrogEngineStarter/1.0",
                    url,
                ]
            )
            validate(raw, kind)
            return raw
        except (OSError, ValueError, subprocess.CalledProcessError) as exc:
            if attempt == 2:
                raise RuntimeError(f"Could not obtain {url}: {exc}") from exc
            time.sleep(2**attempt)


def prepare(key, verify_only):
    z, x, y = key
    path = OUTPUT / str(z) / str(x) / f"{y}.frog"
    try:
        return verify(path, key), False
    except (OSError, ValueError, struct.error) as exc:
        if verify_only:
            raise RuntimeError(f"Missing or invalid tile {path}: {exc}") from exc
    jpg = fetch(f"{EOX}/{z}/{y}/{x}.jpg", "JPEG")
    png = fetch(f"{DEM}/{z}/{x}/{y}.png", "PNG")
    payload = jpg + png
    header = HEADER.pack(b"FG01", z, x, y, len(jpg), len(png), checksum(payload))
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as temp:
        temp.write(header)
        temp.write(payload)
    Path(temp.name).replace(path)
    return len(header) + len(payload), True


def check_landmarks():
    # A valid JPEG or PNG could still have the wrong x/y order. Check both
    # endpoints of the transect and the water at two independently located lakes.
    for name, lat, lon, low, high in [
        ("Simplon Pass", 46.25, 8.03, 1800, 2300),
        ("Lake Maggiore", 45.94, 8.60, 170, 220),
        ("Lake Como", 45.98, 9.22, 170, 220),
        ("Milan", 45.47, 9.19, 80, 190),
        ("Mount Fuji", 35.361, 138.727, 3400, 3900),
        ("Golden Gate Strait", 37.82, -122.495, -150, 10),
        ("Twin Peaks", 37.752, -122.447, 190, 320),
    ]:
        x, y = xy(lat, lon, 11)
        data = (OUTPUT / "11" / str(int(x)) / f"{int(y)}.frog").read_bytes()
        jpg = HEADER.unpack_from(data)[4]
        split = HEADER.size + jpg
        pixel = int(x * 256) % 256, int(y * 256) % 256
        with Image.open(BytesIO(data[split:])) as image:
            r, g, b = image.convert("RGB").getpixel(pixel)
            metres = r * 256 + g - 32768 + (b >= 128)
        if not low <= metres <= high:
            raise ValueError(f"{name} elevation check failed at {metres} m")
        if name.startswith("Lake"):
            with Image.open(BytesIO(data[HEADER.size : split])) as image:
                r, g, b = image.convert("RGB").getpixel(pixel)
            if b <= r:
                raise ValueError(f"{name} imagery check failed at RGB {r}, {g}, {b}")
        print(f"  {name} {metres} m")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--verify",
        action="store_true",
        help="Check every pair without downloading tiles",
    )
    args = parser.parse_args()
    keys = selection()
    print("Tiles by zoom", dict(Counter(key[0] for key in keys)), flush=True)
    total = downloaded = 0
    with ThreadPoolExecutor(max_workers=2) as pool:
        for i, (size, new) in enumerate(
            pool.map(lambda key: prepare(key, args.verify), keys), 1
        ):
            total += size
            downloaded += new
            if i % 20 == 0 or i == len(keys):
                print(
                    f"  {i}/{len(keys)} pairs, {total / (1 << 20):.2f} MiB, {downloaded} new",
                    flush=True,
                )

    check_landmarks()


if __name__ == "__main__":
    main()
