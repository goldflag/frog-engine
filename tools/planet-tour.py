#!/usr/bin/env python3
"""Stream a fixed-clock Vulkan flight to FFmpeg on macOS or Linux."""

import os
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "Planetary flight.mp4"
EXE = ROOT / "run.sh"
SIZE = "1920x1080"
FPS = 60


def render(folder, view, seconds, speed):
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


def main():
    if os.name != "posix" or not shutil.which("ffmpeg"):
        raise SystemExit("Run on macOS or Linux with FFmpeg and libx264 installed")
    os.chdir(ROOT)
    OUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUT.parent, prefix=".planet-tour.") as tmp:
        folder = Path(tmp)
        with (folder / "cuts").open("w") as cuts:
            # Full descent, Italy at 4x, a 3x Fuji circuit excerpt and night at 2x.
            for view, seconds, speed in [(6, 34, 1), (7, 84, 4), (9, 24, 3), (8, 12, 2)]:
                print(f"Rendering route {view}", flush=True)
                print(f"file '{render(folder, view, seconds, speed)}'", file=cuts)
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
                "-c",
                "copy",
                "-movflags",
                "+faststart",
                str(folder / "movie.mp4"),
            ],
            check=True,
        )
        (folder / "movie.mp4").replace(OUT)
    print(f"Wrote {OUT}")


if __name__ == "__main__":
    main()
