#!/usr/bin/env python3
"""Assemble the offline comparison viewer from a local image index and prepared media."""

import argparse
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def assemble(index, folder):
    rows = json.loads(index.read_text(encoding="utf-8"))
    if not isinstance(rows, list) or not rows:
        raise ValueError("The index must be a nonempty array of gallery entries")
    ids = set()
    images = set()
    for row in rows:
        for key in ("id", "type", "title", "place", "topic", "path", "show"):
            if not isinstance(row.get(key), str) or not row[key]:
                raise ValueError(f"Missing {key} in entry {row.get('id')}")
        if row["id"] in ids:
            raise ValueError(f"Duplicate entry {row['id']}")
        ids.add(row["id"])
        images.update(row[key] for key in ("show", "photo", "before", "fallback") if row.get(key))
    for row in rows:
        if row.get("board") and row["board"] not in ids:
            raise ValueError(f"Unknown study sheet {row['board']}")
    for name in sorted(images):
        if Path(name).name != name or "\\" in name:
            raise ValueError(f"Expected an image filename, got {name}")
        thumb = name.split(".")[0] + ".jpg"
        for path in (folder / "media" / name, folder / "thumbnails" / thumb):
            if not path.is_file():
                raise FileNotFoundError(path)

    # Keep the index inside the HTML so the report also works from a file URL.
    data = json.dumps(rows, separators=(",", ":"), ensure_ascii=False).replace("<", "\\u003c")
    template = Path(__file__).with_suffix(".html").read_text(encoding="utf-8")
    page = folder / "index.html"
    pending = folder / "index.partial"
    pending.write_text(template.replace("__REPORT_DATA__", data), encoding="utf-8")
    pending.replace(page)
    print(f"{len(rows)} entries, {len(images)} images in {page}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("index", type=Path, nargs="?", default=ROOT / ".build/photo/gallery/index.json")
    parser.add_argument("--folder", type=Path, default=ROOT / "build/Comparisons")
    args = parser.parse_args()
    try:
        assemble(args.index, args.folder)
    except (OSError, ValueError) as error:
        parser.error(str(error))


if __name__ == "__main__":
    main()
