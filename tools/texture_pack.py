#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3","ispc_texcomp==1.0.1"]
# ///
"""Bake native BC7 mip chains for the globe, Alpine charts and vegetation."""

import argparse
from pathlib import Path

import ispc_texcomp as bc
import numpy as np

DATA = Path(__file__).resolve().parents[1] / "data"
LAYERS = {
    "planet": (8192, 4096),
    "alps": (4096, 4096),
    "swiss": (4096, 4096),
    "foliage": (2048, 2048),
}


def srgb_luts():
    color = np.arange(256) / 255.0
    # Four values in fixed point fit within an unsigned 16-bit sum.
    linear = np.where(color < 0.04045, color / 12.92, ((color + 0.055) / 1.055) ** 2.4)
    lum = np.arange(65536) / (16383 * 4)
    mapped = np.where(lum < 0.0031308, lum * 12.92, 1.055 * lum ** (1 / 2.4) - 0.055)
    return np.rint(16383 * linear).astype("<u2"), np.rint(255 * mapped).astype("u1")


def smaller(pixels, srgb, tables):
    h, w = pixels.shape[:2]
    dest = np.empty((h // 2, w // 2, 4), "u1")
    linear, color = tables
    for index in range(4):
        # The globe carries night radiance in A, independent of the RGB.
        # The foliage image already stores premultiplied linear data.
        sample = pixels[:, :, index]
        use_curve = srgb and index != 3
        values = linear[sample] if use_curve else sample.astype("<u2")
        sums = (
            values[::2, ::2]
            + values[::2, 1::2]
            + values[1::2, ::2]
            + values[1::2, 1::2]
        )
        dest[:, :, index] = color[sums] if use_curve else ((sums + 2) // 4).astype("u1")
    return dest


def block_bytes(w, h):
    # One byte per pixel, stopping at the last complete block row.
    return sum((w >> i) * (h >> i) for i in range(h.bit_length() - 2))


def bake(name, w, h):
    path = DATA / f"{name}.bc7.bin"
    tmp = path.with_suffix(".tmp")
    rgba = np.memmap(DATA / f"{name}.rgba.bin", mode="r", dtype="u1", shape=(h, w, 4))
    alpha = name in ("planet", "foliage")
    profile = bc.BC7EncSettings.from_profile("alpha_basic" if alpha else "basic")
    tables = srgb_luts()
    size = 0
    with tmp.open("wb") as out:
        while h >= 4:
            image = bc.RGBASurface(rgba.tobytes(), w, h)
            payload = bc.compress_blocks_bc7(image, profile)
            if len(payload) != w * h:
                raise ValueError("Encoder emitted an invalid mip level")
            size += len(payload)
            out.write(payload)
            print(f"{name} {w}x{h}  {size / 2**20:.2f} MiB", flush=True)
            if h == 4:
                break
            rgba = smaller(rgba, name != "foliage", tables)
            w //= 2
            h //= 2
    tmp.replace(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "layers", nargs="*", help="Optional subset of planet, alps, swiss and foliage"
    )
    parser.add_argument("--verify", action="store_true")
    args = parser.parse_args()
    layers = args.layers or [k for k in LAYERS if (DATA / f"{k}.rgba.bin").is_file()]
    if not layers:
        raise SystemExit("No source images found")
    for layer in layers:
        if layer not in LAYERS:
            raise SystemExit(f"Unknown layer {layer}")
        w, h = LAYERS[layer]
        if layer == "foliage":
            # The wide atlas adds oblique crown views. A previous square
            # source or BC7-only install can still be packed or verified.
            if args.verify:
                path = DATA / "foliage.bc7.bin"
                square = block_bytes(w, h)
            else:
                path = DATA / "foliage.rgba.bin"
                square = w * h * 4
            size = path.stat().st_size
            if size == 2 * square:
                w *= 2
            elif size != square:
                raise ValueError(f"Invalid foliage size {path}")
        if not args.verify:
            bake(layer, w, h)
        path = DATA / f"{layer}.bc7.bin"
        if path.stat().st_size != block_bytes(w, h):
            raise ValueError(f"Invalid packed image {path}")
        print(f"Checked {path.name}", flush=True)


if __name__ == "__main__":
    main()
