#!/usr/bin/env python3
"""Build an offline city index from Natural Earth populated places 5.1.2."""

import argparse
import hashlib
import struct
import subprocess
import unicodedata
from pathlib import Path
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
ARCHIVE = ROOT / ".build/places/places-simple.zip"
OUTPUT = ROOT / "data/places.tsv"
URL = "https://naturalearth.s3.amazonaws.com/5.1.2/10m_cultural/ne_10m_populated_places_simple.zip"
SHA = "2963ee08f7743f13f37d5243acd77a2f7a510e26a36c7e04b920f1b381f2b251"


def ascii_label(text):
    # The viewer's compact Latin atlas covers printable ASCII.
    text = text.translate(
        str.maketrans({"ø": "o", "Ø": "O", "ł": "l", "Ł": "L", "ß": "ss", "Đ": "D", "đ": "d", "’": "'"})
    )
    return " ".join(unicodedata.normalize("NFKD", text).encode("ascii", "ignore").decode().split())


def read_places():
    with ZipFile(ARCHIVE) as source:
        table = source.read("ne_10m_populated_places_simple.dbf")
    count, offset, stride = struct.unpack_from("<IHH", table, 4)
    fields = {}
    column = 1
    for desc in range(32, offset - 1, 32):
        name = table[desc : desc + 11].rstrip(b"\0").decode("ascii")
        width = table[desc + 16]
        fields[name] = slice(column, column + width)
        column += width
    if stride != column or offset + count * stride > len(table):
        raise ValueError("Invalid populated places table")
    for i in range(count):
        start = offset + i * stride
        row = table[start : start + stride]

        def field(name, row=row):
            return row[fields[name]].decode("utf-8").strip()

        city = ascii_label(field("nameascii") or field("name"))
        country = ascii_label(field("adm0name"))
        lat, lon = float(field("latitude")), float(field("longitude"))
        yield int(field("pop_max")), city, country, lat, lon


def verify(path):
    lines = path.read_text(encoding="ascii").splitlines()
    names = set()
    for line in lines:
        lat, lon, name, country = line.split("\t")
        if not (
            -90 <= float(lat) <= 90
            and -180 <= float(lon) <= 180
            and name
            and country
            and name.isprintable()
            and country.isprintable()
        ):
            raise ValueError(f"Invalid place record {line!r}")
        names.add(name)
    if len(lines) != 7342 or not {"New York", "Tokyo", "Lima", "Cairo"} <= names:
        raise ValueError("Incomplete city index")
    print(f"Checked {len(lines):,} places, {path.stat().st_size / 1024:.0f} KiB")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify", action="store_true")
    parser.add_argument("--offline", action="store_true")
    args = parser.parse_args()
    if args.verify:
        verify(OUTPUT)
        return
    if not ARCHIVE.exists() and not args.offline:
        ARCHIVE.parent.mkdir(parents=True, exist_ok=True)
        pending = ARCHIVE.with_suffix(".part")
        subprocess.run(
            ["curl", "-fsSL", "--retry", "2", "--max-time", "60", URL, "-o", pending], check=True
        )
        if hashlib.sha256(pending.read_bytes()).hexdigest() != SHA:
            raise ValueError("Unexpected Natural Earth download")
        pending.replace(ARCHIVE)
    if hashlib.sha256(ARCHIVE.read_bytes()).hexdigest() != SHA:
        raise ValueError("Unexpected Natural Earth archive")
    rows = sorted(read_places(), key=lambda row: -row[0])
    temp = OUTPUT.with_suffix(".tmp")
    with temp.open("w", encoding="ascii", newline="\n") as out:
        for _, name, country, lat, lon in rows:
            print(f"{lat:.6f}", f"{lon:.6f}", name, country, sep="\t", file=out)
    verify(temp)
    temp.replace(OUTPUT)


if __name__ == "__main__":
    main()
