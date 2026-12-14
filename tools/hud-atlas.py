# /// script
# requires-python = ">=3.11,<3.14"
# dependencies = ["Pillow==11.3.0", "numpy==2.3.1", "scipy==1.16.0"]
# ///
"""Rebuild the checked-in HUD texture with uv run tools/hud-atlas.py.

The renderer has no font library dependency. Each printable ASCII character and
the degree sign get a 64x64 distance field, with 42 texels per em. The last two
rows contain the mountain logo and a plain white sample for colored triangles.
"""
from hashlib import sha256
from pathlib import Path
from urllib.request import urlopen

import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt

ROOT = Path(__file__).resolve().parents[1]
INTER = "https://raw.githubusercontent.com/google/fonts/e1d6480102fed30739fead0faee463101f892c8f/ofl/inter/"
SS = 8


def fetch(name, path, digest):
    if not path.is_file():
        path.parent.mkdir(parents=True, exist_ok=True)
        with urlopen(INTER + name, timeout=30) as resource:
            data = resource.read()
        if sha256(data).hexdigest() != digest:
            raise ValueError(f"Unexpected {name} download")
        path.write_bytes(data)
    if sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Incorrect {name} checksum")
    return path


def encode(image):
    mask = np.asarray(image) >= 128
    sdf = distance_transform_edt(mask) - distance_transform_edt(~mask)
    # Distances between pixel centres include half a pixel at the contour.
    sdf -= np.sign(sdf) * 0.5
    sdf = sdf.reshape(image.height // SS, SS, image.width // SS, SS).mean(axis=(1, 3))
    return np.rint(255 * np.clip(sdf / (12 * SS) + 0.5, 0, 1)).astype(np.uint8)


def build():
    ttf = fetch("Inter%5Bopsz,wght%5D.ttf", ROOT / ".build/hud/Inter.ttf",
                "29160a80ff49ddcab2c97711247e08b1fab27a484a329ce8b813d820dc559031")
    fetch("OFL.txt", ROOT / "data/hud-Inter-OFL.txt",
          "5b9321a4298cfeb6b34354164a1c3afc3db114569984c502b9b35d988fd58c57")
    font = ImageFont.truetype(ttf, 42 * SS)
    font.set_variation_by_axes([14, 570])
    atlas = np.zeros((512, 1024), dtype=np.uint8)
    advances = []
    for i in range(96):
        glyph = chr(32 + i) if i < 95 else '°'
        advances.append(round(font.getlength(glyph) * 4 / SS))
        if glyph == ' ':
            continue
        cell = Image.new("L", (64 * SS, 64 * SS))
        ImageDraw.Draw(cell).text((9 * SS, 44 * SS), glyph, 255, font, anchor='ls')
        x, y = i % 16 * 64, i // 16 * 64
        atlas[y:y + 64, x:x + 64] = encode(cell)
    logo = Image.new("L", (128 * SS, 128 * SS))
    pencil = ImageDraw.Draw(logo)
    for points in [
        [(7, 101), (57, 21), (72, 45), (62, 61), (57, 53), (26, 101)],
        [(39, 101), (83, 33), (124, 101), (103, 101), (83, 67), (61, 101)],
    ]:
        pencil.polygon([(x * SS, y * SS) for x, y in points], 255)
    atlas[384:, :128] = encode(logo)
    atlas[384:, 128:256] = 255
    atlas.tofile(ROOT / "data/hud.r8")
    print("Advances in quarter texels (src/hud_painter.hpp)")
    for i in range(0, len(advances), 16):
        print("    " + ", ".join(map(str, advances[i:i + 16])) + ",")


if __name__ == "__main__":
    build()
