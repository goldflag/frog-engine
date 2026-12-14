#!/usr/bin/env python3
"""Stream a fixed-clock Vulkan flight to FFmpeg on macOS or Linux."""

import argparse
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "build"
EXE = ROOT / "run.sh"
SIZE = "1920x1080"
FPS = 60


def render(folder, view, seconds, speed, start=0, hour=None):
    name = f"view-{view}.mp4"
    output = folder / name
    reader, writer = os.pipe()
    # Explicit descriptors keep diagnostic output out of the raw video bytes.
    with os.fdopen(reader, "rb") as source, os.fdopen(writer, "wb") as sink:
        encode = [
            "ffmpeg",
            "-hide_banner",
            "-loglevel",
            "error",
            "-nostdin",
            "-progress",
            str(folder / "progress"),
            "-f",
            "rawvideo",
            "-pixel_format",
            "bgra",
            "-video_size",
            SIZE,
            "-framerate",
            str(FPS),
            "-i",
            "pipe:0",
            "-an",
            "-c:v",
            "libx264",
            "-crf",
            "16",
            "-threads",
            "8",
            "-preset",
            "fast",
            "-pix_fmt",
            "yuv420p",
            "-vf",
            "scale=out_color_matrix=bt709",
            "-colorspace",
            "bt709",
            "-color_primaries",
            "bt709",
            "-color_trc",
            "bt709",
            str(output),
        ]
        with subprocess.Popen(encode, stdin=source) as encoder:
            source.close()
            try:
                subprocess.run(
                    [
                        str(EXE),
                        "--view",
                        str(view),
                        "--time",
                        str(start),
                        *(["--hour", str(hour)] if hour is not None else []),
                        "--clean",
                        "--size",
                        SIZE,
                        "--frames",
                        str(seconds * FPS // speed),
                        "--hz",
                        str(FPS // speed),
                        "--offline",
                        "--cache",
                        str(folder / "cache"),
                        "--raw",
                        f"/dev/fd/{writer}",
                    ],
                    pass_fds=(writer,),
                    check=True,
                )
            finally:
                sink.close()
            if encoder.wait():
                raise RuntimeError(f"FFmpeg failed encoding {name}")
    return name


def chapters(folder, view, title):
    output = subprocess.check_output([EXE, "--view", str(view), "--chapters"], text=True)
    items = []
    for line in output.splitlines():
        time, sep, title = line.partition("\t")
        if sep and time.isdecimal():
            items.append((int(time), title))
    if (
        not items
        or items[0][0] != 0
        or sorted({t for t, _ in items}) != [t for t, _ in items]
    ):
        raise ValueError("Could not read chapter times from the viewer")
    # The world route loops at worldFlightSeconds. The open-ended Bay
    # orbit gets a short closing shot after the last chapter.
    duration = 268 if view == 15 else items[-1][0] + 12
    if duration <= items[-1][0]:
        raise ValueError("Last chapter lies outside the flight")
    with (folder / "chapters").open("w") as info:
        print(";FFMETADATA1", file=info)
        print(f"title={title} | Frog Engine", file=info)
        for (start, name), (end, _) in zip(items, items[1:] + [(duration, "")]):
            label = "".join("\\" + c if c in "=;#\\" else c for c in name)
            print(
                f"[CHAPTER]\nTIMEBASE=1/1\nSTART={start}\nEND={end}\ntitle={label}",
                file=info,
            )
    return duration


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    selection = parser.add_mutually_exclusive_group()
    selection.add_argument(
        "--world", action="store_true", help="One complete world tour with chapter markers"
    )
    selection.add_argument(
        "--bay", action="store_true", help="Full Bay flight with chapter markers"
    )
    selection.add_argument(
        "--highlights",
        action="store_true",
        help="Short daytime and evening Bay flight excerpts",
    )
    options = parser.parse_args()
    if os.name != "posix" or not shutil.which("ffmpeg"):
        raise SystemExit("Run on macOS or Linux with FFmpeg and libx264 installed")
    os.chdir(ROOT)
    BUILD.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=BUILD, prefix=".planet-tour.") as tmp:
        folder = Path(tmp)
        metadata = []
        if options.bay or options.world:
            view, title = (15, "World Tour") if options.world else (0, "San Francisco")
            duration = chapters(folder, view, title)
            out = BUILD / f"{title}.mp4"
            scenes = [(view, duration, 1)]
            metadata = [
                "-i",
                str(folder / "chapters"),
                "-map_metadata",
                "1",
                "-map_chapters",
                "1",
            ]
        elif options.highlights:
            out = BUILD / "Bay highlights.mp4"
            scenes = [
                (0, 6, 1, 13),
                (0, 9, 1, 29),
                (0, 6, 1, 47),
                (0, 6, 1, 107),
                (0, 5, 1, 162),
                (0, 6, 1, 207),
                (0, 4, 1, 165, 20.1),
                (0, 6, 1, 246, 19.95),
            ]
        else:
            out = BUILD / "Planetary flight.mp4"
            scenes = [(6, 34, 1), (7, 84, 4), (9, 24, 3), (8, 12, 2)]
        with (folder / "cuts").open("w") as cuts:
            for i, scene in enumerate(scenes):
                print(f"Rendering {out.stem} clip {i + 1} of {len(scenes)}", flush=True)
                product = folder / render(folder, *scene)
                name = f"clip-{i}.mp4"
                product.rename(folder / name)
                print(f"file '{name}'", file=cuts)
        subprocess.run(
            [
                "ffmpeg",
                "-hide_banner",
                "-loglevel",
                "error",
                "-nostdin",
                "-f",
                "concat",
                "-safe",
                "0",
                "-i",
                str(folder / "cuts"),
                *metadata,
                "-c",
                "copy",
                "-movflags",
                "+faststart",
                str(folder / "movie.mp4"),
            ],
            check=True,
        )
        (folder / "movie.mp4").replace(out)
    print(f"Wrote {out}")


if __name__ == "__main__":
    main()
