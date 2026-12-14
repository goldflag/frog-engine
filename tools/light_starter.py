#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow>=11,<14"]
# ///
"""Cache the night flight coverage in OpenFreeMap's native vector format."""

import argparse
import json

import city_starter

# Geographic centres and half widths in kilometres. Include the far shore
# of each river, or in the Bay, the port on the mainland.
AREAS = {
    "bay": (37.788, -122.357, 21, 57),
    "manhattan": (40.748, -73.986, 17, 46),
    "paris": (48.857, 2.338, 16, 43),
    "london": (51.508, -.141, 16, 43),
    "milan": (45.486, 9.183, 13, 37),
    "tokyo": (35.636, 139.736, 18, 52),
    "alps": (46.558, 7.986, 9, 52),
    "fuji": (35.36, 138.72, 9, 52),
    "ksfo": (37.615, -122.38, 12, 32),
    "rjtt": (35.55, 139.78, 12, 32),
    "heathrow": (51.47, -.454, 10, 28),
    "kennedy": (40.64, -73.78, 10, 29),
    "de-gaulle": (49.01, 2.55, 9, 28),
    "chicago": (41.88, -87.71, 14, 36),
    "vegas": (36.12, -115.18, 14, 32),
    "hong-kong": (22.32, 114.14, 12, 32),
    "shanghai": (31.234, 121.486, 13, 38),
    "singapore": (1.33, 103.82, 13, 36),
    "cape-town": (-33.952, 18.56, 16, 37),
    "cairo": (30.045, 31.226, 13, 36),
    "dubai": (25.241, 55.305, 12, 35),
    "sydney": (-33.90, 151.18, 12, 34),
    "rio": (-22.93, -43.235, 12, 34),
}


def selection(region):
    lat, lon, streets, main = AREAS[region]
    keys = set()
    for zoom, km in ((10, main), (12, streets)):
        keys.update(city_starter.window([(lat, lon)], zoom, km*1000))
    return sorted(keys)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("regions", nargs="*", help="Flight centres to include. The default includes every listed region.")
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--list", action="store_true")
    args = parser.parse_args()
    areas = args.regions or list(AREAS)
    if not set(areas) <= AREAS.keys():
        parser.error("Choose from " + ", ".join(AREAS))
    template = None
    if not (args.verify or args.list):
        template = json.loads(city_starter.get(city_starter.PLANET))["tiles"][0]
    seen = set()
    limit = 96 << 20
    for name in areas:
        keys = sorted(set(selection(name)) - seen)
        seen.update(keys)
        if args.list:
            print(name, len(keys))
            continue
        size = count = 0
        for key in keys:
            length, fresh = city_starter.vector(key, template, limit)
            limit -= length
            if limit < 0:
                raise ValueError("Demonstration data exceeds 96 MiB")
            size += length
            count += fresh
        print(f"{name}: {len(keys)} tiles, {count} new, {size/1e6:.2f} MB",flush=True)
    print(f"{len(seen)} lighting tiles")


if __name__ == "__main__":
    main()
