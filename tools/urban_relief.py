#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["pillow>=11,<14", "numpy>=2,<3", "scipy>=1.14,<2", "mapbox-vector-tile>=2.2,<3"]
# ///
"""Recover a street-level terrain estimate from the offline Terrarium pages."""

import argparse
import gzip
import io
import math
import struct

import numpy as np
import mapbox_vector_tile
from mapbox_vector_tile.Mapbox import vector_tile_pb2
from PIL import Image, ImageDraw
from scipy import ndimage

import city_starter
import starter

# These urban elevation sources include rooftops and tree crowns. Other
# cities with a good bare-earth DTM (e.g. London or Manhattan) keep it.
# Per region: reference centre, low plain and height of the river terrace.
REGIONS = {
    "paris": (48.86, 2.326, 29.0, 32.4),
    "tokyo": (35.675, 139.739, 0.0, 2.75),
    "milan": (45.48, 9.186, None, None),
}
SIDE = 1024
ZOOM = 13


def read(z, x, y):
    path = starter.OUTPUT / str(z) / str(x) / f"{y}.frog"
    if not path.is_file():
        return None
    data = path.read_bytes()
    magic, tz, tx, ty, a, b, digest = starter.HEADER.unpack_from(data)
    body = data[starter.HEADER.size:]
    if (magic, tz, tx, ty) != (b"FG01", z, x, y) or len(body) != a+b or starter.checksum(body) != digest:
        raise ValueError(f"Bad starter record {path}")
    with Image.open(io.BytesIO(body[a:])) as image:
        rgb = np.asarray(image.convert("RGB"), dtype=np.float32)
    return rgb @ np.array([256, 1, 1/256], dtype=np.float32) - 32768.


def mosaic(west, north, z):
    scale = 1 << (ZOOM - z)
    a, b = west // scale, north // scale
    i, j = a // 256, b // 256
    u, v = (a + SIDE // scale - 1) // 256, (b + SIDE // scale - 1) // 256
    tiles = np.full(((v-j+1)*256, (u-i+1)*256), np.nan, dtype=np.float32)
    for y in range(j, v+1):
        for x in range(i, u+1):
            part = read(z,x,y)
            if part is None:
                continue
            r,c=(y-j)*256,(x-i)*256
            tiles[r:r+256,c:c+256] = part
    r,c=b%256,a%256
    crop = tiles[r:r+SIDE//scale,c:c+SIDE//scale]
    if scale == 1:
        return crop
    return ndimage.zoom(crop, scale, order=1, mode="nearest",grid_mode=True)


def water_tile(x, y):
    """Rasterise only the river and sea features on the elevation grid."""
    path = city_starter.VECTOR / str(ZOOM) / str(x) / f"{y}.city"
    data = path.read_bytes()
    magic, z, tx, ty, size, zero, digest = starter.HEADER.unpack_from(data)
    body = data[starter.HEADER.size:]
    if (magic, z, tx, ty) != (b"FV01", ZOOM, x, y) or size != len(body) or zero or digest != starter.checksum(body):
        raise ValueError(f"Bad water source {path}")
    tile = vector_tile_pb2.tile.FromString(gzip.decompress(body))
    water = vector_tile_pb2.tile()
    water.layers.extend(layer for layer in tile.layers if layer.name == "water")
    mask = Image.new("1", (256,256))
    if not water.layers:
        return mask
    layer = mapbox_vector_tile.decode(water.SerializeToString(), default_options={"y_coord_down":True})["water"]
    scale = 256 / layer["extent"]
    draw=ImageDraw.Draw(mask)
    for feature in layer["features"]:
        if feature["properties"].get("class") not in ("river", "ocean", "dock"):
            continue
        geom=feature["geometry"]
        coords=geom["coordinates"]
        for polygon in ([coords] if geom["type"]=="Polygon" else coords):
            for i,ring in enumerate(polygon):
                if len(ring)>=3:
                    draw.polygon([(round(u*scale-.5),round(v*scale-.5)) for u,v in ring],fill=int(i==0))
    return mask


def water_distance(west,north,pitch):
    # The connected mask eliminates per-tile slopes. Include cut polygons
    # at page boundaries and exclude elevated park ponds and swimming pools.
    region=Image.new("1",(SIDE,SIDE))
    for y in range(north//256, (north+SIDE+255)//256):
        for x in range(west//256,(west+SIDE+255)//256):
            region.paste(water_tile(x,y),(x*256-west,y*256-north))
    return ndimage.distance_transform_edt(~np.asarray(region))*pitch


def ground(name):
    lat,lon,plain,terrace = REGIONS[name]
    x,y=starter.xy(lat,lon,ZOOM)
    west,north=(round(q*64)*4-SIDE//2 for q in (x,y))
    raw=mosaic(west,north,13)
    for z in [12,11]:
        if np.isfinite(raw).all():
            break
        raw=np.where(np.isfinite(raw),raw,mosaic(west,north,z))
    if not np.isfinite(raw).all():
        raise ValueError(f"Missing {name} starter pages. Run uv run tools/city_starter.py {name}")
    pitch=math.tau * 6371000 * math.cos(math.radians(lat)) / (256 << ZOOM)
    raw=np.maximum(raw,0.)
    # Open the whole connected mosaic before resampling it for any tile.
    # Erosion removes isolated surface objects. Dilation restores the
    # foothills and ridges underlying them. A second, longer span limits
    # the grade over groups of contiguous roofs and elevated highways.
    def opened(metres):
        return ndimage.grey_opening(raw, size=2*round(metres/pitch)+1)
    local=opened(79.)
    broad=opened(218.)
    h=np.minimum(local, broad + 4.)
    if plain is not None:
        # Use a low bank on the flat urban reach. The water polygon
        # itself is cut back to the hydraulic datum in the vertex shader.
        h=np.maximum(h,terrace)
        floodplain=ndimage.gaussian_filter((broad<plain+1.25).astype(np.float32),113./pitch)
        h-=np.maximum(0.,h-terrace)*np.minimum(1.,floodplain*1.13)
    h=ndimage.gaussian_filter(h, 48./pitch)
    if plain is not None:
        # Keep the ground behind a quay nearly level. Recover the local
        # terrain over the following blocks instead of forming a steep
        # ramp to a bridge deck at every partially wet texel.
        distance=water_distance(west,north,pitch)
        apron={"paris":31.56,"tokyo":2.26}[name]
        cap=apron+.048*np.maximum(0.,distance-27.)
        fitted=ndimage.gaussian_filter(np.minimum(h,cap), 17./pitch)
        blend=np.clip((460.-distance)/230.,0.,1.)
        h+=(fitted-h)*blend*blend*(3.-2.*blend)
    print(f"{name:<8} {pitch:.1f} m samples, p95 slope {np.percentile(abs(np.diff(raw)),95)/pitch:.3f} → {np.percentile(abs(np.diff(h)),95)/pitch:.3f}")
    return struct.pack("<II",west,north)+np.rint(h*6).clip(0,65535).astype("<u2").tobytes()


def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument("cities",nargs="*",help="Paris, Tokyo or Milan, default all three")
    cli.add_argument("--verify",action="store_true")
    args=cli.parse_args()
    names=sorted(set(n.lower() for n in args.cities) or REGIONS)
    if not set(names)<=REGIONS.keys():
        cli.error("Choose from "+", ".join(REGIONS))
    content=b"".join(ground(name) for name in names)
    pack=struct.pack("<4sII",b"FGD1",len(names),starter.checksum(content))+content
    path=starter.OUTPUT/"grade.bin"
    if args.verify:
        if path.read_bytes()!=pack:
            raise SystemExit(f"Stale grade pack {path}")
    else:
        tmp=path.with_suffix(".tmp")
        tmp.write_bytes(pack)
        tmp.replace(path)
    print(f"{path} ({len(pack):,} bytes)")


if __name__=="__main__":
    main()
