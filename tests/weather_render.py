"""Offline atmosphere regression checks on rendered pixels. Requires Pillow."""

import argparse
import cmath
import csv
import math
import subprocess
import tempfile
from pathlib import Path

from PIL import Image, ImageChops, ImageFilter, ImageStat

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--exe", type=Path, default=root / ".build/release/frog")
parser.add_argument("--validation", action="store_true")
args = parser.parse_args()
# Odd dimensions exercise the borders of all four half-resolution slices
# and the tiled quarter-resolution aerial perspective grid.
size = (673, 379)
command = [args.exe.resolve(), "--offline", "--no-stream", "--no-vectors", "--clean"]
if args.validation:
    command.append("--validation")


def run(*flags, dimensions=size):
    resolution = f"{dimensions[0]}x{dimensions[1]}"
    result = subprocess.run([*command, "--size", resolution, *map(str, flags)], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True, timeout=300)
    if result.returncode or "VUID-" in result.stdout or "Validation Error" in result.stdout:
        raise RuntimeError(result.stdout)


def capture(directory, views, *flags):
    directory.mkdir()
    poses = directory / "poses.csv"
    with poses.open("w", newline="") as table:
        writer = csv.writer(table)
        writer.writerow(["lat_deg", "lon_deg", "height_m", "reference", "yaw_deg",
                         "pitch_deg", "vfov_deg", "hour", "world_s", "weather"])
        writer.writerows(views.values())
    run("--cameras", poses, "--sequence", directory, "--samples", 4, *flags)
    frames = {}
    for i, name in enumerate(views):
        with Image.open(directory / f"frame-{i:06d}.png") as png:
            if png.size != size:
                raise RuntimeError(f"Unexpected dimensions {png.size}")
            # Measure the image above the data credits.
            frames[name] = png.crop((0, 0, size[0], int(.74 * size[1]))).convert("L")
    return frames


def mean(image):
    return ImageStat.Stat(image).mean[0]


def difference(a, b):
    return mean(ImageChops.difference(a, b))


def check(condition, message):
    if not condition:
        raise RuntimeError(message)


def record(path, count, *flags):
    run(*flags, "--raw", path, "--frames", count, "--hz", 60)
    stride = size[0] * size[1] * 4
    check(path.stat().st_size == count * stride, "Truncated motion capture")
    with path.open("rb") as data:
        frames = []
        for _ in range(count):
            frame = Image.frombytes("RGBA", size, data.read(stride), "raw", "BGRA")
            frames.append(frame.crop((0, 0, size[0], int(.74 * size[1]))).convert("L"))
    return frames


def detail(image):
    return ImageChops.subtract(image, image.filter(ImageFilter.BoxBlur(4)), offset=128)


def shadow_grid(png, pose):
    """Measure edge alignment with the 896 m shadow grid in sunlit water."""
    lat = math.radians(float(pose["lat_deg"]))
    lon = math.radians(float(pose["lon_deg"]))
    east = (-math.sin(lon), math.cos(lon), 0.)
    up = (math.cos(lon)*math.cos(lat), math.sin(lon)*math.cos(lat), math.sin(lat))

    def project(name):
        vector = [float(pose[f"{name}_{axis}"]) for axis in "xyz"]
        return (sum(a*b for a, b in zip(vector, east)), sum(a*b for a, b in zip(vector, up)))

    sx, sy = project("sun")
    fx, fy = project("forward")
    rx, ry = project("right")
    dx, dy = project("down")
    height = float(pose["alt_m"])
    radius = 6371000.
    chord = height * (2*radius+height)
    focal = float(pose["fx_px"])
    luma = png.convert("L")
    # Keep the angular size of the detail band when checking larger
    # renders. One pixel in the gallery spans about 1/1400 radians.
    blur = ImageFilter.GaussianBlur(max(1., focal/1400.))
    edges = ImageChops.difference(luma, luma.filter(blur))
    w, h = luma.size
    left, top, right, bottom = int(.045*w), int(.711*h), int(.41*w), int(.92*h)
    # A uniform sunlit ocean would also have a low grid score.
    water = ImageStat.Stat(luma.crop((left, top, right, bottom)))
    check(water.stddev[0] > .18*water.mean[0], "Missing cloud shadows in the sun glitter")
    count = total = 0
    base = peak = 0j
    for row in range(top, bottom):
        v = (row+.5-.5*h)/focal
        for col in range(left, right):
            # Intersect the camera ray with sea level, then project
            # along the sunlight onto the local tangent plane.
            u = (col+.5-.5*w)/focal
            x = fx + rx*u + dx*v
            y = fy + ry*u + dy*v
            b = -(radius+height)*y
            t = chord / (b+math.sqrt(b*b-chord*(1.+u*u+v*v)))
            east_m = t*x - (height+t*y)*sx/sy
            phase = cmath.exp(1j*math.tau*east_m/896.)
            value = edges.getpixel((col, row))
            count += 1
            total += value
            base += phase
            peak += value*phase
    check(total > count, "Missing cloud detail over the Pacific")
    # Remove the contribution of the finite, perspective-shaped crop.
    return abs(peak/total - base/count)


def screen_grid(image):
    """Detect straight creases between samples of the 384 by 384 view map."""
    w, h = image.size
    patch = image.convert("L").crop((int(.015*w), int(.69*h), int(.41*w), int(.925*h)))

    def strength(view, extent):
        # Sum absolute second differences across each row, then measure
        # the component with the exact period of the shadow samples.
        n = view.width
        data = view.tobytes()
        rows = [sum(abs(a - 2*b + c) for a, b, c in
                    zip(data[j-n:j], data[j:j+n], data[j+n:j+2*n]))
                for j in range(n, len(data)-n, n)]
        average = sum(rows)/len(rows)
        check(average > 0., "Missing contrast in the shadow diagnostic")
        return abs(sum((v-average)*cmath.exp(1j*math.tau*384*i/extent)
                       for i, v in enumerate(rows)) / sum(rows))

    return max(strength(patch, h), strength(patch.transpose(Image.Transpose.TRANSPOSE), w))


with tempfile.TemporaryDirectory() as scratch:
    folder = Path(scratch)
    command.extend(["--cache", folder / "cache"])
    # The solar disc grazes the horizon in this interval. Changes to its
    # visibility must not switch the whole frame between two exposures.
    cases = {}
    for preset in ("clear", "fair", "broken"):
        for i in range(18):
            cases[preset, i] = (37.795, -122.385, 340, "msl", 297, 10, 45,
                                round(18.89 + .04 * i, 2), 3, preset)
    probes = {
        "fog": (37.83, -122.49, 210, "msl", 142, -6, 33, 6.5, 210, "fog"),
        "storm": (37.747, -122.4, 5250, "msl", 207.3, -16, 52, 21.4, 4.001, "storm"),
        "ice": (37.79, -122.38, 10300, "msl", 263, -4, 47, 16.4, 18, "fair"),
        "orbit": (37.795, -122.385, 513000, "msl", 310, -32, 51, 14.7, 12, "broken"),
    }
    for h in (27998, 28002, 95998, 96002):
        probes[h] = (37.795, -122.385, h, "msl", 297, -38, 54, 15.7, 12, "broken")
    cases.update(probes)
    cases["repeat"] = probes["fog"]
    frames = capture(folder / "weather", cases)
    for preset in ("clear", "fair", "broken"):
        brightness = [mean(frames[preset, i]) for i in range(18)]
        jump = max(abs(a - b) for a, b in zip(brightness, brightness[1:]))
        print(f"{preset} sunset, largest luminance change {jump:.1f} of 255")
        check(jump < 20, f"Abrupt sunset exposure in {preset}")
    check(difference(frames["fog"], frames["repeat"]) < .1,
          "A frozen fog exposure depends on earlier views")
    for height in (28000, 96000):
        change = difference(frames[height-2], frames[height+2])
        check(change < 4, f"Visible jump crossing {height} m ({change:.1f})")
    disabled = capture(folder / "disabled", probes, "--no-clouds")
    for key in ("fog", "ice", 28002, "orbit"):
        change = difference(frames[key], disabled[key])
        print(f"{key}, mean weather contribution {change:.1f} of 255")
        check(change > 2, f"Missing weather at {key}")
    quiet = capture(folder / "quiet", {"storm": probes["storm"]}, "--no-lightning")
    change = difference(frames["storm"], quiet["storm"])
    check(change > 1, "The discharge no longer illuminates the cloud above it")
    print(f"In-cloud lightning contribution {change:.1f} of 255")

    # Reproduce the oblique view from frame 31 of tools/examples/weather.csv.
    record_path = folder / "stratosphere.csv"
    image_path = folder / "stratosphere.png"
    stratosphere = ("--at", 37.795, -122.385, 26000, 297, -12, "--fov", 54,
                    "--hour", 15.7, "--weather", "broken", "--time", 12)
    run(*stratosphere, "--samples", 6, "--still", image_path,
        "--poses", record_path, dimensions=(1345, 759))
    with Image.open(image_path) as image, record_path.open() as table:
        grid = shadow_grid(image, next(csv.DictReader(table)))
    print(f"Stratosphere shadow grid alignment {grid:.4f}")
    check(grid < .022, "Regular shadow grid visible in the ocean reflection")

    # At display resolution the new perspective map must also avoid
    # revealing its own axes, even before history has accumulated.
    raw_path = folder / "ocean.bgra"
    display = (2560, 1440)
    run(*stratosphere, "--frames", 1, "--raw", raw_path, dimensions=display)
    ocean = Image.frombytes("RGBA", display, raw_path.read_bytes(), "raw", "BGRA")
    alignment = screen_grid(ocean)
    print(f"Live shadow grid alignment {alignment:.4f}")
    check(alignment < .02, "Blocky edges in the live shadow map")

    # A PNG resets temporal history. Use moving-video output to exercise
    # the interleaved cloud march and both reprojections at an odd size.
    calm = record(folder / "calm.bgra", 32, "--at", 37.795, -122.385, 10300,
                  240, -14, "--fov", 54, "--hour", 14, "--weather", "cumulus", "--wind", 0, 0)
    changes = [difference(a, b) for a, b in zip(calm[12:], calm[13:])]
    print(f"Calm clouds, peak mean frame difference {max(changes):.2f} of 255")
    check(max(changes) < 2., "Unstable temporal cloud reconstruction")

    # Compare the fast descent with the same path rendered independently
    # at each pose. Ignore low-frequency differences in camera adaptation.
    flight = ("--view", 14, "--time", 42, "--weather", "broken")
    live = record(folder / "flight.bgra", 16, *flight)
    reference = record(folder / "reference.bgra", 16, *flight, "--samples", 6)
    errors = [difference(detail(a), detail(b)) for a, b in zip(live[6:], reference[6:])]
    print(f"Flight detail, mean error {sum(errors) / len(errors):.2f} of 255")
    check(max(errors) < 5., "Lost cloud detail during a fast descent")
