"""Exercise the actual Vulkan renderer, with no reference images or window system."""

import argparse
import csv
import math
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
    if (
        result.returncode
        or "VUID-" in result.stdout
        or "Validation Error" in result.stdout
    ):
        raise RuntimeError(f"{options} failed\n{result.stdout}")
    return result.stdout


def still(*options):
    path = temp / "still.png"
    if path.exists():
        path.unlink()
    run(*options, "--still", path, "--frames", 1)
    return path.read_bytes()


def poses(path):
    with path.open(newline="") as data:
        return [
            {key: float(v) for key, v in row.items()} for row in csv.DictReader(data)
        ]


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
    city = (root / "data/bay.h16.bin").is_file()
    if city:
        views.extend(("--view", 0, "--time", sec) for sec in (34, 115, 165, 210))
        views.extend(
            [
                ("--at", 37.795, -122.385, 235, 268, -12, "--hour", 20),
                ("--at", 35.4184, 138.734, 1590, 27, -21, "--hour", 15.5),
            ]
        )
    for view in views:
        if still(*view) != still(*view, "--no-cull"):
            raise RuntimeError(f"Culling changed pixels for {view}")
    print(f"Culling matches the complete mesh in {len(views)} views.")
    if city:
        center = ("--view", 0, "--time", 34)
        reference = still(*center)
        if still(*center) != reference:
            raise RuntimeError("District changed on repeated capture")
        for option in ("--no-shadows", "--no-city", "--no-traffic"):
            if reference == still(*center, option):
                raise RuntimeError(f"{option} made no visible difference downtown")
        park = ("--at", 37.769, -122.464, 146, 282, -12, "--hour", 17.5)
        if (root / "data/bay.trees.bin").exists() and still(*park) == still(
            *park, "--no-trees"
        ):
            raise RuntimeError("Tree toggle made no visible difference in the park")
        for samples in (1, 2, 4, 8):
            png = temp / f"raster-{samples}.png"
            record = temp / f"raster-{samples}.csv"
            info = run(
                "--view", 0, "--time", 113, "--msaa", samples,
                "--still", png, "--poses", record,
            )
            if png.stat().st_size < 10000:
                raise RuntimeError(f"Empty {samples}-sample image")
            expected = samples if "plus temporal resolve" in info else 0
            if poses(record)[0]["frozen_samples"] != expected:
                raise RuntimeError(f"Incorrect spatial sampling for --msaa {samples}")
        info = run("--place", "Golden Gate Bridge", "--still", temp / "gate.png")
        if "Golden Gate Bridge" not in info:
            raise RuntimeError("Golden Gate landmark search failed")
        info = run(
            "--at",
            37.7898,
            -122.395333,
            510,
            0,
            -90,
            "--orbit",
            "--still",
            temp / "tower.png",
        )
        if "Focus: 181 Fremont" not in info:
            raise RuntimeError("Orbit missed 181 Fremont")
        trace = temp / "measure" / "trace.csv"
        run("--view", 0, "--time", 24, "--bench", 13, "--trace", trace)
        with trace.open() as csvfile:
            samples = list(csv.DictReader(csvfile))
        if len(samples) != 13 or any(
            int(row["frame"]) != i
            or float(row["host_ms"]) <= 0
            or abs(float(row["route_s"]) - (24 + (i + 1) / 60)) > 1.0e-6
            for i, row in enumerate(samples)
        ):
            raise RuntimeError("Trace frame order or time base mismatch")
        print(
            "Bay toggles, repeated captures, MSAA, search, picking and timing trace passed."
        )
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
    if (root / "data/starter/11").is_dir() and still(
        "--view", 7, "--time", 62
    ) == still("--view", 7, "--time", 62, "--no-stream"):
        raise RuntimeError("The offline tile cache made no visible difference")
    camera = temp / "poses" / "camera.csv"
    still("--at", 0, 0, 25000, 0, 0, "--fov", 90, "--poses", camera)
    # At the prime meridian on the equator, north is +Z and east is +Y.
    (origin,) = poses(camera)
    expected = {
        "eye_x_m": 6396000,
        "eye_y_m": 0,
        "eye_z_m": 0,
        "right_y": 1,
        "down_x": -1,
        "forward_z": 1,
        "fx_px": 250,
        "fy_px": 250,
        "cx_px": 400,
        "cy_px": 250,
        "width_px": 800,
        "height_px": 500,
        "frozen_samples": 8,
    }
    if any(abs(origin[k] - v) > 1e-8 for k, v in expected.items()):
        raise RuntimeError("Camera intrinsics or Earth-fixed axes changed")
    info = run(
        "--view", 1, "--sequence", temp, "--frames", 3, "--hz", 60, "--poses", camera
    )
    path = poses(camera)
    if len(path) != 3 or any(
        row["frame"] != i or not math.isclose(row["world_s"], i / 60)
        for i, row in enumerate(path)
    ):
        raise RuntimeError("Expected one pose for every saved frame")
    for row in path:
        for axis in ("right", "down", "forward", "sun"):
            if not math.isclose(sum(row[f"{axis}_{c}"] ** 2 for c in "xyz"), 1):
                raise RuntimeError(f"Invalid camera axis {axis}")
    frames = [(temp / f"frame-{i:06}.png").read_bytes() for i in range(3)]
    if (
        len(set(frames)) != 3
        or frames[0] != still("--view", 1)
        or frames[2] != still("--view", 1, "--time", 2 / 60)
    ):
        raise RuntimeError(
            "Fixed-step capture diverged from the corresponding camera time"
        )
    if "Swiss inset" in info and frames[0] == still("--view", 1, "--no-detail"):
        raise RuntimeError("The Swiss inset made no difference")
    raw = temp / "sequence.bgra"
    run(
        "--view",
        1,
        "--raw",
        raw,
        "--frames",
        3,
        "--hz",
        60,
        "--disk-mib",
        0,
        "--poses",
        camera,
    )
    raw_path = poses(camera)
    if len(raw_path) != len(path) or any(
        row["frozen_samples"] != 0 or (row | {"frozen_samples": 8}) != reference
        for row, reference in zip(raw_path, path)
    ):
        raise RuntimeError("PNG and raw output used different cameras")
    if raw.stat().st_size != 800 * 500 * 4 * 3:
        raise RuntimeError("Raw capture has missing pixels or row padding")
    pixels = raw.read_bytes()
    if pixels[: 800 * 500 * 4] == pixels[-800 * 500 * 4 :]:
        raise RuntimeError("Raw capture camera did not advance")
    run(
        "--view", 1, "--raw", raw, "--frames", 3, "--hz", 60, "--samples", 5, "--poses", camera
    )
    if poses(camera) != [row | {"frozen_samples": 5} for row in path]:
        raise RuntimeError("Integrated exposures changed camera or time")
    integrated = raw.read_bytes()
    run("--view", 1, "--time", 2 / 60, "--raw", raw, "--frames", 1, "--samples", 5)
    if integrated[-800 * 500 * 4 :] != raw.read_bytes() or integrated == pixels:
        raise RuntimeError("A supersampled video frame depends on earlier frames")
    print(
        "Fixed-step PNG and BGRA captures, camera poses and terrain selection passed."
    )
