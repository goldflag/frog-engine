#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3", "ispc_texcomp==1.0.1", "opencv-python-headless>=4.9,<6"]
# ///
"""Pack CC0 Poly Haven interiors and original displays for nearby windows. See rooms.md."""

import argparse
import hashlib
import shutil
import subprocess
from pathlib import Path

import cv2
import ispc_texcomp as bc
import numpy as np
from texture_pack import DATA

# Four variations each for shelving, cafes, boutiques and lobbies.
# Centre azimuth in turns within the source panorama, green-channel gain.
# The crop faces into the room and excludes the street behind the camera.
VIEWS = [
    ("decor_shop", 0.769, 1.0),
    ("witsand_woolshop", 0.815, 1.0),
    ("gear_store", 0.273, 0.90),
    ("witsand_woolshop", 0.326, 1.0),
    ("comfy_cafe", 0.331, 1.0),
    ("warm_bar", 0.719, 0.96),
    ("warm_restaurant_night", 0.291, 1.0),
    ("comfy_cafe", 0.589, 1.0),
    ("blue_photo_studio", 0.266, 1.0),
    ("decor_shop", 0.137, 1.0),
    ("brown_photostudio_05", 0.208, 1.0),
    ("colorful_studio", 0.392, 1.0),
    ("st_fagans_interior", 0.672, 0.94),
    ("wooden_lounge", 0.421, 1.0),
    ("large_corridor", 0.375, 1.0),
    ("lythwood_lounge", 0.123, 0.95),
    # Extra domestic interiors, department stores and restaurants.
    ("photo_studio_london_hall", 0.288, 1.0),
    ("brown_photostudio_03", 0.846, 1.0),
    ("kiara_interior", 0.14, 1.0),
    ("relax_inn_seaview_suite", 0.295, 1.0),
    ("relax_inn_seaview_suite", 0.808, 1.0),
    ("cabin", 0.846, 1.0),
    ("warm_reception_dinner", 0.789, 1.0),
    ("warm_restaurant", 0.144, 0.95),
]
CACHE = DATA.parent / ".build" / "rooms"
HASHES = Path(__file__).with_suffix(".sha256")
OUTPUT = DATA / "rooms.bc7.bin"
W, H = 1024, 512
LEVELS = H.bit_length() - 2
DISPLAY_COUNT = 24
SIZE = (len(VIEWS) + DISPLAY_COUNT // 2) * sum((W >> i) * (H >> i) for i in range(LEVELS))


def download(name, digests):
    filename = f"{name}_2k.hdr"
    source = CACHE / filename
    if not source.is_file():
        url = f"https://dl.polyhaven.org/file/ph-assets/HDRIs/hdr/2k/{filename}"
        tmp = source.with_suffix(".part")
        subprocess.run(
            [
                "curl",
                "--fail",
                "--show-error",
                "--silent",
                "--location",
                "--connect-timeout",
                "7",
                "--max-time",
                "60",
                "--max-filesize",
                "11000000",
                "--user-agent",
                "FrogEngine/0.5 asset preparation",
                url,
                "--output",
                tmp,
            ],
            check=True,
        )
        verify(tmp, digests[filename])
        tmp.replace(source)
    else:
        verify(source, digests[filename])
    return source


def verify(path, digest):
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Unexpected data in {path}. Verify the source before changing its digest.")


def hemisphere(source, centre, green):
    hdri = cv2.imread(str(source), cv2.IMREAD_UNCHANGED)
    if hdri is None or hdri.shape != (2 * H, 2 * W, 3) or hdri.dtype != np.float32:
        raise ValueError(f"Unexpected Radiance HDR format in {source}")
    x = round(centre * 2 * W) - W // 2
    # The front hemisphere spans 180 degrees horizontally and vertically.
    # Preserve detail in the middle at the horizon. Always average in linear light.
    room = hdri[:, (x + np.arange(W)) % (2 * W), ::-1]
    room = room.reshape(H, 2, W, 3).mean(axis=1)
    # Expose for material midtones at eye level. Retain the warm cast of
    # tungsten bulbs, and shoulder extreme light sources before filtering.
    band = room[H // 3 : 2 * H // 3, W // 8 : 7 * W // 8]
    grey = np.percentile(band, 67, axis=(0, 1)).astype(np.float32)
    gain = 0.068 / max(float(grey[1]), 1e-6)
    room *= gain * np.clip((grey[1] / np.maximum(grey, 1e-6)) ** 0.62, 0.69, 2.3)
    room[:, :, 1] *= green
    peak = np.max(room, axis=2, keepdims=True)
    room /= 1.0 + peak / 1.9
    return room


def encode(room, settings):
    # Fourth-root RGB retains shadow detail while allowing values up to
    # four in a linearly filtered UNORM BC7 block. Inverse in shop_rooms.glsl.
    rgba = np.empty((*room.shape[:2], 4), dtype=np.uint8)
    rgba[:, :, :3] = np.rint(255 * np.sqrt(np.sqrt(room * 0.25)))
    rgba[:, :, 3] = 255
    h, w = room.shape[:2]
    return bc.compress_blocks_bc7(bc.RGBASurface(rgba.tobytes(), w, h), settings)


def displays(rebuild):
    # Two square, padded windows on each additional array layer. Keep
    # premultiplied colour and coverage separate from the HDR encoding.
    paths = [CACHE / "displays" / f"{i:02d}.png" for i in range(DISPLAY_COUNT)]
    if rebuild or not all(p.is_file() for p in paths):
        blender = shutil.which("blender")
        if not blender:
            raise RuntimeError("Building the display layers requires Blender 5. See tools/rooms.md.")
        script = Path(__file__).with_name("room_displays.py")
        subprocess.run(
            [blender, "-b", "--factory-startup", "-t", "5", "--python-exit-code", "1", "--python", script],
            check=True,
        )

    def read(path):
        bgra = cv2.imread(str(path), cv2.IMREAD_UNCHANGED)
        if bgra is None or bgra.shape != (768, 768, 4) or bgra.dtype != np.uint16:
            raise ValueError(f"Unexpected foreground image in {path}")
        rgba = bgra[:, :, [2, 1, 0, 3]].astype(np.float32) / 65535.0
        rgb = rgba[:, :, :3]
        rgb[:] = np.where(rgb < 0.04045, rgb / 12.92, ((rgb + 0.055) / 1.055) ** 2.4)
        rgb *= rgba[:, :, 3:]
        return cv2.resize(rgba, (H, H), interpolation=cv2.INTER_AREA)

    return [np.hstack((read(a), read(b))) for a, b in zip(paths[::2], paths[1::2])]


def encode_display(layer, settings):
    # Store alpha * sqrt(colour) for good shadow precision. The shader
    # recovers premultiplied light without black fringes around thin objects.
    rgba = layer.copy()
    rgba[:, :, :3] = np.sqrt(rgba[:, :, :3] * rgba[:, :, 3:])
    pixels = np.rint(255 * np.clip(rgba, 0, 1)).astype(np.uint8)
    h, w = pixels.shape[:2]
    return bc.compress_blocks_bc7(bc.RGBASurface(pixels.tobytes(), w, h), settings)


def bake(rebuild):
    if len(VIEWS) != 24 or DISPLAY_COUNT != 24:
        raise ValueError("Update room_atlas.glsl and the runtime loader before changing the layer layout")
    CACHE.mkdir(parents=True, exist_ok=True)
    digests = {name: digest for digest, name in (line.split() for line in HASHES.read_text().splitlines())}
    files = {name: download(name, digests) for name in dict.fromkeys(v[0] for v in VIEWS)}
    layers = [hemisphere(files[name], centre, green) for name, centre, green in VIEWS]
    layers.extend(displays(rebuild))
    settings = bc.BC7EncSettings.from_profile("basic")
    alpha = bc.BC7EncSettings.from_profile("alpha_basic")
    tmp = OUTPUT.with_suffix(".tmp")
    with tmp.open("wb") as target:
        for i in range(LEVELS):
            w, h = W >> i, H >> i
            for j, image in enumerate(layers):
                target.write(encode(image, settings) if j < len(VIEWS) else encode_display(image, alpha))
                if i + 1 < LEVELS:
                    layers[j] = image.reshape(h // 2, 2, w // 2, 2, -1).mean(axis=(1, 3))
            print(f"{len(layers)} layers at {w}x{h}, {target.tell() / 2**20:.2f} MiB", flush=True)
    if tmp.stat().st_size != SIZE:
        raise ValueError(f"Unexpected BC7 array size in {tmp}")
    tmp.replace(OUTPUT)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--verify", action="store_true", help="Check byte count and report the local pack SHA-256"
    )
    parser.add_argument("--render", action="store_true", help="Rebuild the original Blender display layers")
    options = parser.parse_args()
    if not options.verify:
        bake(options.render)
    if OUTPUT.stat().st_size != SIZE:
        raise ValueError(f"Unexpected BC7 array size in {OUTPUT}")
    print(f"{hashlib.sha256(OUTPUT.read_bytes()).hexdigest()}  {OUTPUT}")
