#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "pillow>=11,<14", "ispc_texcomp==1.0.1", "scipy>=1.15,<2"]
# ///
"""Create GPU-ready city textures, including contact occlusion and mip levels."""

import argparse
import struct
from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image, ImageDraw
from runtime_files import block_bytes
from scipy.ndimage import gaussian_filter

DATA = Path(__file__).resolve().parents[1] / "data"


def ground():
    # Slight indirect light falloff around the bases of buildings, independent
    # of the sun direction. A filtered footprint atlas also works beyond the
    # moving shadow map's range. Keep it separate from the albedo.
    footprints = Image.new("L", (8192, 8192))
    draw = ImageDraw.Draw(footprints)
    path = DATA / "bay.buildings.bin"
    with path.open("rb") as stream:
        magic, count, point_count, _ = struct.unpack("<4sIII", stream.read(16))
        if magic != b"FB03":
            raise ValueError("Unsupported footprint version")
        data = stream.read(40 * count)
        pts = np.fromfile(stream, "<f4", 2 * point_count).reshape(-1, 2)
    pts = np.floor(pts / 3 + 4096).astype("i4")
    for _, first, n, _, _, h, base, _, _ in struct.iter_unpack("<QIIIIffII", data):
        if base < 1:
            draw.polygon(
                pts[first : first + n].ravel().tolist(), fill=int(min(255, 80 + h * 9))
            )
    mask = np.asarray(footprints.resize((4096, 4096), Image.Resampling.BOX), dtype="f4")
    ao = gaussian_filter(mask, 0.78) * 0.68 + gaussian_filter(mask, 2.7) * 0.32
    cover, canopy = np.asarray(Image.open(DATA / "bay.cover.png")).transpose(2, 0, 1)
    green = np.maximum(canopy, (cover == 10).astype("u1") * 78)
    water = np.fromfile(DATA / "bay.water.bin", "u1").reshape(4096, 4096)
    light = np.asarray(Image.open(DATA / "bay.lights.png"))
    return Image.fromarray(
        np.stack([water, green, ao.astype("u1"), 255 - light], axis=2)
    )


def reflections():
    # Ray intersections against the actual skyline, independent of view and
    # draw order. The top ten bits store half-metres above sea level; the low
    # six carry a small signature for the reflected facade.
    dem = np.fromfile(DATA / "bay.h16.bin", "<u2").reshape((4096, 4096))
    path = DATA / "bay.buildings.bin"
    with path.open("rb") as src:
        magic, n, v, _ = struct.unpack("<4sIII", src.read(16))
        if magic != b"FB03":
            raise ValueError("Unknown buildings format")
        records = src.read(n * 40)
        points = np.fromfile(src, "<f4", 2 * v).reshape(-1, 2)
    out = Image.new("I", (4096, 4096))
    draw = ImageDraw.Draw(out)
    cuts = []
    for uid, first, count, _, _, height, _, _, _ in struct.iter_unpack(
        "<QIIIIffII", records
    ):
        loop = points[first : first + count]
        if abs(loop[0, 0] - 2700) > 3500 or abs(loop[0, 1] - 400) > 3500:
            continue
        x, z = loop.mean(axis=0)
        raw = int(dem[int(z / 6 + 2048), int(x / 6 + 2048)])
        level = min(1023, round((raw * 0.1 + height) * 2))
        poly = (loop - (2700, 400)) * (2.0 / 3.0) + 2048.0
        cuts.append((level * 64 + (uid & 63), first, poly.ravel().tolist()))
    for code, _, poly in sorted(cuts):
        draw.polygon(poly, fill=code)
    encoded = np.array(out, dtype="<u2")
    if np.max(encoded) < 300 * 128 or np.count_nonzero(encoded) < 1000000:
        raise ValueError("Missing downtown silhouettes")
    dest = DATA / "bay.skyline.bin"
    encoded.tofile(dest.with_suffix(".tmp"))
    dest.with_suffix(".tmp").replace(dest)
    print(f"{len(cuts)} silhouettes in {dest.name}", flush=True)


def encode(name, image, roads=False, header=b""):
    path = DATA / f"bay.{name}.bin"
    tmp = path.with_suffix(".tmp")
    side = 4096 if name == "ground" else 8192
    if image.size != (side, side):
        raise ValueError(f"Bad {name} resolution {image.size}")
    channels = name == "ground"
    profile = bc.BC7EncSettings.from_profile("alpha_fast" if channels else "fast")
    if roads:
        image = image.split()
    elif not channels:
        image = image.convert("RGB")
    with tmp.open("wb") as out:
        out.write(header)
        while side >= 4:
            if roads:
                # BC5's source is two interleaved channels. Resize separately
                # to avoid premultiplication by the encoded road width.
                src = Image.merge("LA", image).tobytes()
                block = bc.compress_blocks_bc5(
                    bc.RGBASurface(src, side, side, side * 2)
                )
            else:
                src = image.convert("RGBA").tobytes()
                block = bc.compress_blocks_bc7(bc.RGBASurface(src, side, side), profile)
            if len(block) != side * side:
                raise ValueError("Invalid block count")
            out.write(block)
            side //= 2

            def smaller(im, side=side):
                return im.resize((side, side), Image.Resampling.BOX)

            if channels:
                # Each plane is independent. Alpha stores inverse illumination,
                # so a premultiplied filter would move the coast near streets.
                image = Image.merge("RGBA", tuple(map(smaller, image.split())))
            else:
                image = tuple(map(smaller, image)) if roads else smaller(image)
    tmp.replace(path)
    print(f"{path.name} {path.stat().st_size / 1048576:.1f} MiB", flush=True)


def verify(name):
    path = DATA / f"bay.{name}.bin"
    w = 4096 if name == "ground" else 8192
    size = 4096**2 * 2 if name == "skyline" else block_bytes(w, w)
    if path.stat().st_size != size:
        raise ValueError(f"Bad length for {path}")
    if name == "skyline":
        height = np.memmap(path, dtype="<u2", mode="r") >> 6
        if height.max() < 600 or np.count_nonzero(height) < 1_000_000:
            raise ValueError("Incomplete skyline")
    else:
        with path.open("rb") as stream:
            while w >= 4:
                first = stream.read(16)
                if len(first) != 16 or (name != "roads" and first[0] == 0):
                    raise ValueError(f"Bad block in {name} at {w}px")
                stream.seek(w * w - 16, 1)
                w //= 2
    print(f"Verified {path.name}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("layers", nargs="*")
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    layers = ("roads", "ground", "photo", "downtown", "skyline")
    for name in args.layers or layers:
        if name not in layers:
            raise SystemExit(f"Unknown layer {name}")
        if args.verify:
            verify(name)
            continue
        if name == "roads":
            encode(name, Image.open(DATA / "bay.roads.png"), True)
        elif name == "skyline":
            reflections()
        elif name == "ground":
            encode(name, ground())
        elif name in {"photo", "downtown"}:
            encode(
                name,
                Image.open(DATA / ("bay.jpg" if name == "photo" else "downtown.jpg")),
            )
        verify(name)
