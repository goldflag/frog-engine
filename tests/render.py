"""Exercise the actual Vulkan renderer, with no reference images or window system."""

import argparse
import subprocess
import tempfile
from pathlib import Path

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--exe", type=Path, default=root / ".build/release/frog")
parser.add_argument("--validation", action="store_true")
args = parser.parse_args()
command = [args.exe.resolve(), "--clean", "--size", "800x500"]
if args.validation:
    command.append("--validation")


def run(*options):
    result = subprocess.run(
        [*command, *map(str, options)],
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
        check=False,
        timeout=60,
    )
    if result.returncode or "VUID-" in result.stdout or "Validation Error" in result.stdout:
        raise RuntimeError(f"{options} failed\n{result.stdout}")
    return result.stdout


def still(*options):
    path = temp / "still.png"
    if path.exists():
        path.unlink()
    run(*options, "--still", path, "--frames", 1)
    return path.read_bytes()


(root / ".build").mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root / ".build") as scratch:
    temp = Path(scratch)
    command.extend(["--offline", "--cache", str(temp / "cache")])
    views = [("--view", i) for i in range(1, 5)] + [
        ("--view", 1, "--time", 37.25, "--fov", 23),
        ("--view", 6, "--time", 16.5),
        ("--view", 6, "--time", 20.5),
        ("--view", 7, "--time", 53.5),
        ("--view", 7, "--time", 72, "--no-alps"),
        ("--view", 9, "--time", 59, "--no-alps"),
        ("--view", 9, "--time", 122, "--fov", 78),
        ("--place", "Mount Fuji"),
        ("--at", -14, 179.995, 18000, 100, -54),
        ("--at", 89.995, -165, 6700, 5, -50),
        ("--at", -47, 165, 550, 190, 4, "--no-stream"),
        ("--view", 1, "--orbit"),
        ("--at", 46.55, 8, 24000, 0, -85, "--orbit"),
        ("--at", 46.55, 7.98, 4500, 93, -68),
        ("--at", 46.53, 8.2, 1700, 315, 7, "--no-detail"),
    ]
    for view in views:
        if still(*view) != still(*view, "--no-cull"):
            raise RuntimeError(f"Culling changed pixels for {view}")
    print(f"Culling matches the complete mesh in {len(views)} views.")
    if still("--view", 5) == still("--view", 5, "--no-clouds"):
        raise RuntimeError("Cloud toggle did not affect the globe")
    if still("--view", 8) == still("--view", 8, "--hour", 12):
        raise RuntimeError("Local time did not change night lighting")
    info = run("--place", "-22.3, -175", "--still", temp / "regional.png")
    if "regional overview" not in info:
        raise RuntimeError("An uncached location should use the regional map offline")
    if (root / "data/places.tsv").is_file():
        info = run("--place", "London, Canada", "--still", temp / "london.png")
        if "London, Canada" not in info:
            raise RuntimeError("City search ignored the country")
    if (root / "data/starter/11").is_dir() and still("--view", 7, "--time", 62) == still(
        "--view", 7, "--time", 62, "--no-stream"
    ):
        raise RuntimeError("The offline tile cache made no visible difference")
    info = run("--view", 1, "--sequence", temp, "--frames", 3, "--hz", 60)
    frames = [(temp / f"frame-{i:06}.png").read_bytes() for i in range(3)]
    if (
        len(set(frames)) != 3
        or frames[0] != still("--view", 1)
        or frames[2] != still("--view", 1, "--time", 2 / 60)
    ):
        raise RuntimeError("Fixed-step capture diverged from the corresponding camera time")
    if "Swiss inset" in info and frames[0] == still("--view", 1, "--no-detail"):
        raise RuntimeError("The Swiss inset made no difference")
    raw = temp / "sequence.bgra"
    run("--view", 1, "--raw", raw, "--frames", 3, "--hz", 60, "--disk-mib", 0)
    if raw.stat().st_size != 800 * 500 * 4 * 3:
        raise RuntimeError("Raw capture has missing pixels or row padding")
    pixels = raw.read_bytes()
    if pixels[: 800 * 500 * 4] == pixels[-800 * 500 * 4 :]:
        raise RuntimeError("Raw capture camera did not advance")
    print("Fixed-step PNG and BGRA captures and terrain selection passed.")
