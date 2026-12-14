#!/usr/bin/env python3
"""Build the optional visual airfield layer from a pinned OurAirports snapshot."""

import argparse
import csv
import hashlib
import math
import re
import struct
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build/airports"
OUTPUT = ROOT / "data/runways.bin"
REVISION = "085194b3e688c3456ef8d2322f89f0d9b99fafbf"
REPO = "https://raw.githubusercontent.com/davidmegginson/ourairports-data/"
DIGESTS = {
    "airports.csv": "accb930f25d580781f53ab931265ffbe532966599849dbf74aab7a80cdd89476",
    "runways.csv": "550048b56a508e1cfde34a9dbd06ed09f7f1b62b60afb2b4a7ada269b076a5ce",
}
HEADER = struct.Struct("<4sIII")
RECORD = struct.Struct("<iiiifffHHI")
DEGREE = math.pi * 6371000.0 / 180
FOOT = 0.3048


def source(filename, offline):
    path = CACHE / filename
    if not path.is_file():
        if offline:
            raise FileNotFoundError(path)
        CACHE.mkdir(parents=True, exist_ok=True)
        with tempfile.TemporaryDirectory(dir=CACHE) as scratch:
            tmp = Path(scratch) / path.name
            subprocess.run(
                ["curl", "-fsSL", "--retry", "2", "--max-time", "120", "--max-filesize",
                 "30000000", "-o", str(tmp), REPO+REVISION+"/"+filename],
                check=True,
            )
            if hashlib.sha256(tmp.read_bytes()).hexdigest() != DIGESTS[filename]:
                raise ValueError(f"Unexpected upstream content for {filename}")
            tmp.replace(path)
    if hashlib.sha256(path.read_bytes()).hexdigest() != DIGESTS[filename]:
        raise ValueError(f"Incorrect checksum for {path}")
    with path.open(encoding="utf-8-sig", newline="") as f:
        yield from csv.DictReader(f)


def designator(text):
    m = re.fullmatch(r"(\d\d?)([LCR]?)", text.strip())
    if not m or not 1 <= int(m[1]) <= 36:
        return 0
    return int(m[1]) + (("", "L", "C", "R").index(m[2]) << 6)


def runway(row, field):
    if row["closed"] != "0" or not field or field["type"] == "closed":
        return None
    surface = row["surface"].upper()
    if not surface.startswith(("ASP", "CON", "PEM", "BIT", "PAV", "MAC", "COM")):
        return None
    low, high = designator(row["le_ident"]), designator(row["he_ident"])
    if not low or not high:
        return None
    if abs((low & 63) - (high & 63)) != 18:
        return None
    width = float(row["width_ft"]) * FOOT
    length = float(row["length_ft"]) * FOOT
    if not 10 <= width <= 96 or not 400 <= length <= 6300:
        return None

    def endpoint(side, other):
        lat = float(row[side+"_latitude_deg"])
        lon = float(row[side+"_longitude_deg"])
        raw = row[side+"_elevation_ft"] or row[other+"_elevation_ft"] or field["elevation_ft"]
        elevation = float(raw) * FOOT
        if not (-80 <= lat <= 80 and -180 <= lon <= 180 and -3 <= elevation <= 5400):
            raise ValueError
        shift = float(row[side+"_displaced_threshold_ft"] or 0)*FOOT
        if not 0 <= shift <= .55*length:
            raise ValueError
        return lat, lon, max(0.1, elevation), round(shift * 2)

    lat, lon, a, u = endpoint("le", "he")
    lat2, lon2, b, v = endpoint("he", "le")
    c = math.cos(math.radians(.5*(lat+lat2)))
    span = DEGREE * math.hypot(lat-lat2, c*math.remainder(lon-lon2, 360))
    if not 400 <= span <= 6300 or abs(span-length) > .085*length or abs(b-a) > span*.036 or (u+v)*.5 > .6*span:
        return None
    flags = low | (high << 8)
    if row["lighted"] == "1":
        flags |= 1 << 16
    if surface.startswith("CON"):
        flags |= 1 << 17
    if field["scheduled_service"] == "yes" and width >= 28 and span > 1500:
        flags |= 1 << 18
    return RECORD.pack(*(round(x*1e7) for x in (lat, lon, lat2, lon2)), a, b, width, u, v, flags)


def checksum(data):
    h = 2166136261
    for byte in data:
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def verify(data):
    magic, size, count, digest = HEADER.unpack_from(data)
    body = data[HEADER.size:]
    if (magic != b"FRA1" or size != RECORD.size or len(body) != count*size or
            not 8000 <= count < 30000 or digest != checksum(body)):
        raise ValueError("Invalid FRA1 runway pack")
    records = list(RECORD.iter_unpack(body))
    for place, lat, lon, expected in [
        ("Haneda", 35.55, 139.79, 4), ("Heathrow", 51.47, -.453, 2),
        ("San Francisco", 37.615, -122.38, 4), ("Cape Town", -33.97, 18.60, 2),
    ]:
        nearby = [r for r in records if abs((r[0]+r[2])*5e-8-lat)<.045 and abs((r[1]+r[3])*5e-8-lon)<.045]
        if len(nearby) < expected:
            raise ValueError(f"Missing runway at {place}")
    lit = sum(bool(row[-1] & 65536) for row in records)
    print(f"Verified {count:,} paved runways, {lit:,} reported with lighting")


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--offline", action="store_true")
    p.add_argument("--verify", action="store_true")
    args = p.parse_args()
    if args.verify:
        verify(OUTPUT.read_bytes())
        return
    airports = {v["ident"]: v for v in source("airports.csv", args.offline)}
    strips = []
    for row in source("runways.csv", args.offline):
        try:
            strip = runway(row, airports.get(row["airport_ident"]))
        except ValueError:
            continue
        if strip:
            strips.append(strip)
    body = b"".join(strips)
    data = HEADER.pack(b"FRA1", RECORD.size, len(strips), checksum(body)) + body
    verify(data)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as staging:
        tmp = Path(staging) / OUTPUT.name
        tmp.write_bytes(data)
        tmp.replace(OUTPUT)


if __name__ == "__main__":
    main()
