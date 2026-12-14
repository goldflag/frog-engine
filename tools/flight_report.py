#!/usr/bin/env python3
"""Build a local chapter player for a San Francisco film and a separate GPU timing run."""

import argparse
import csv
import json
import math
import re
import subprocess
from pathlib import Path
from urllib.parse import quote

ROOT = Path(__file__).resolve().parents[1]


def movie_info(path):
    metadata = json.loads(
        subprocess.check_output(
            [
                "ffprobe",
                "-v",
                "error",
                "-select_streams",
                "v:0",
                "-show_entries",
                "stream=avg_frame_rate,nb_frames:chapter=start_time:chapter_tags=title",
                "-of",
                "json",
                path.resolve(),
            ]
        )
    )
    video = metadata["streams"][0]
    chapters = [
        (float(c["start_time"]), c["tags"]["title"])
        for c in metadata.get("chapters", [])
    ]
    if video["avg_frame_rate"] != "60/1" or not chapters or chapters[0][0] != 0:
        raise ValueError("Expected the chaptered 60 Hz film from planet-tour.py --bay")
    return int(video["nb_frames"]), chapters


def summarize(trace, log, movie):
    count, chapters = movie_info(movie)
    lines = log.read_text(encoding="utf-8")
    target = re.search(r"Target: (\d+)x(\d+) \| Allocated ([\d.]+) MiB", lines)
    device = re.search(r"GPU: (.+)", lines)
    rate = re.search(r"Offscreen, (\d+) frames, \d+x\d+: ([\d.]+) fps", lines)
    if (
        not target
        or not device
        or not rate
        or int(rate[1]) != count
        or "Ready in" not in lines
        or "| view 0 |" not in lines
    ):
        raise ValueError(
            "Expected the complete offline view 0 benchmark log matching the movie"
        )
    samples = []
    with trace.open(newline="") as file:
        for i, row in enumerate(csv.DictReader(file)):
            # The benchmark starts on the first tick. The film also has a frame at t=0.
            if int(row["frame"]) != i or not math.isclose(
                float(row["route_s"]), (i + 1) / 60, abs_tol=1e-6
            ):
                raise ValueError(
                    f"Expected a continuous route from time zero at row {i + 1}"
                )
            if not row["gpu_ms"]:
                raise ValueError("The timing run needs GPU timestamps")
            sample = [
                float(row[k])
                for k in ("gpu_ms", "cpu_ms", "alt_m", "lat", "lon", "uploads")
            ]
            if not all(math.isfinite(v) for v in sample):
                raise ValueError(f"Non-finite value in row {i + 1}")
            samples.append([round(v, p) for v, p in zip(sample, (5, 5, 1, 5, 5, 0))])
    if len(samples) != count or not count:
        raise ValueError(f"Expected {count} samples, received {len(samples)}")
    return {
        "movie": quote(movie.name),
        "chapters": chapters,
        "samples": samples,
        "device": device[1],
        "size": f"{target[1]} × {target[2]}",
        "allocation": float(target[3]),
        "fps": float(rate[2]),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path, help="CSV from --trace")
    parser.add_argument(
        "log", type=Path, help="Standard output from the same benchmark"
    )
    parser.add_argument("--movie", type=Path, default=ROOT / "build/San Francisco.mp4")
    args = parser.parse_args()
    profile = summarize(args.trace, args.log, args.movie)
    data = json.dumps(profile, separators=(",", ":"), allow_nan=False).replace(
        "<", r"\u003c"
    )
    template = Path(__file__).with_suffix(".html").read_text(encoding="utf-8")
    output = args.movie.with_name("Bay performance.html")
    if output.resolve() in {p.resolve() for p in (args.movie, args.trace, args.log)}:
        raise ValueError(
            "Give the movie and benchmark files different names from the report"
        )
    output.write_text(template.replace("__PROFILE__", data), encoding="utf-8")
    print(f"Wrote {output}")


if __name__ == "__main__":
    main()
