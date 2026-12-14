#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2.1,<3", "pillow>=11,<14", "h5py>=3.11,<4", "ispc_texcomp==1.0.1"]
# ///
"""Build the global water reflectance and bathymetry atlas. See ocean.md."""

import argparse
import struct
import subprocess
import tempfile
from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image

import planet
import texture_pack

ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / ".build" / "ocean-colour"
PACK = ROOT / "data" / "ocean.bc7.bin"
SOURCE = "https://www.oceancolour.org/thredds/dodsC/"
YEAR = (
    SOURCE + "cci/v6.0-release/geographic/annual/rrs/2024/"
    "ESACCI-OC-L3S-RRS-MERGED-1Y_YEARLY_4km_GEO_PML_RRS-2024-fv6.0.nc"
)
MONTH = SOURCE + "CCI_ALL-v6.0-MONTHLY"
BANDS = 665, 560, 490, 443
DATES = 1, 4, 7, 10
FULL = (4096, 2048)
HALF = (2048, 1024)
# Radiance / downwelling irradiance in inverse steradians. Retain
# resolution in the blue offshore tail with a square root encoding.
SCALE = np.float32(.052)


def hashes():
    src = Path(__file__).with_suffix(".sha256").read_text().splitlines()
    return {name: digest for digest, name in map(str.split, src)}


def reflectance(month, band, checksums, offline):
    # Sample the same pixel centres in the 4 km annual map and the
    # seasonal subsets. The latter begin on the first of each 4x4 group.
    stride = 4 if month else 1
    t = 315 + month if month else 0
    var = f"Rrs_{band}"
    query = f"{var}.{var}[{t}:1:{t}][0:{stride}:4319][0:{stride}:8639]"
    url = (MONTH if month else YEAR) + ".dods?" + query
    target = CACHE / f"2024-{month:02d}-{band}.dods"
    checksum = checksums[target.name]
    if not target.is_file() or planet.digest(target) != checksum:
        if offline:
            raise FileNotFoundError(f"Invalid or missing observation {target}")
        print(f"Reading {target.name}", flush=True)
        with tempfile.TemporaryDirectory(dir=CACHE) as work:
            part = Path(work) / target.name
            subprocess.run(
                [
                    "curl", "--fail", "--location", "--globoff", "--compressed", "--silent",
                    "--show-error", "--connect-timeout", "12", "--max-time", "180", "--retry", "2",
                    "--max-filesize", "150000000", "--output", str(part), url,
                ],
                check=True,
            )
            if planet.digest(part) != checksum:
                raise ValueError(f"Unexpected OC-CCI source revision for {target.name}")
            part.replace(target)
    h, w = 4320 // stride, 8640 // stride
    # A single variable without dimension maps in DAP2 has a DDS and
    # a pair of XDR counts followed by big endian IEEE 754 numbers.
    with target.open("rb") as stream:
        header, separator, raw = stream.read(1024).partition(b"Data:\n")
    expected = f"Float32 {var}[time = 1][lat = {h}][lon = {w}]".encode()
    offset = len(header) + len(separator) + 8
    if (
        expected not in header or not separator or struct.unpack(">II", raw[:8]) != (h*w, h*w)
        or target.stat().st_size != offset + h*w*4
    ):
        raise ValueError(f"Malformed OPeNDAP variable in {target}")
    return np.memmap(target, mode="r", shape=(h,w), dtype=">f4", offset=offset)


def spectrum(month, checksums, offline):
    # Keep the live working set well below four full source rasters. The
    # three wide display bands are approximations, not a colourimetric fit.
    sources = [reflectance(month,b,checksums,offline) for b in BANDS]
    h,w = sources[0].shape
    step = 1 if month else 2
    values = np.zeros((h//step,w//step,4),dtype=np.float32)
    for i in range(0,h,96):
        planes = np.array([b[i:i+96] for b in sources],dtype=np.float32)
        valid = np.all((planes>-.004) & (planes<.18), axis=0)
        planes[:,~valid] = 0
        red,green,cyan,blue = np.clip(planes,0,SCALE)
        v = np.stack((.78*red+.22*green,.76*green+.24*cyan,.31*cyan+.69*blue,valid),axis=-1)
        if not month:
            v = .25*(v[::2,::2]+v[::2,1::2]+v[1::2,::2]+v[1::2,1::2])
        values[i//step:i//step+len(v)] = v
    if month:
        # Align the sparse samples to the centres of the coarse cells.
        values = .625*values+.375*np.roll(values,-1,axis=1)
        values[:-1] = .625*values[:-1]+.375*values[1:]
    return values


def resize(pixels, shape, kernel=Image.Resampling.BILINEAR):
    return np.stack([np.asarray(planet.resample(Image.fromarray(v),shape,kernel))
                     for v in pixels.transpose(2,0,1)],axis=-1)


def interpolate(premul):
    # Fill clouds and coast-adjacent gaps from progressively wider wet
    # neighbourhoods. Avoid extrapolation over continents and polar ice.
    neutral = np.array([.00050,.0022,.0039],dtype=np.float32)
    result = np.broadcast_to(neutral,premul.shape[:2]+(3,)).copy()
    w,h = premul.shape[1],premul.shape[0]
    for scale in (32,8,2,1):
        src = premul
        if scale>1:
            src = resize(resize(premul, (w//scale,h//scale)),(w,h))
        a = src[:,:,3:4]
        result += np.clip(a*4,0,1) * (src[:,:,:3]/np.maximum(a,.0001) - result)
    return result


def depths(offline):
    signed = planet.relief_grid(offline)
    # Work in depth space before the logarithm. Mask land so deep water
    # on the edge of a steep coast is not pulled up to sea level.
    sea = (signed<0).astype(np.float32)
    metrics = resize(np.stack((np.maximum(-signed,0),sea),axis=-1),FULL)
    metres = metrics[:,:,0]/np.maximum(.10,metrics[:,:,1])
    return np.clip(np.log2(1.+metres)/13.,0.,1.)


def channel(values):
    return np.rint(np.clip(values,0.,1.)*255).astype('u1')


def seasonal(month, annual, checksums, offline):
    # The monthly sampling lattice is four times coarser than the
    # original annual chart. Smooth both in the same geometry before
    # taking their ratio so a small river plume stays in its estuary.
    low = (1080, 540)
    a = resize(annual, low)
    b = resize(spectrum(month, checksums, offline), low)
    baseline = a[:,:,:3] / np.maximum(a[:,:,3:4], .0001)
    current = b[:,:,:3] / np.maximum(b[:,:,3:4], .0001)
    support = np.minimum(a[:,:,3:4], b[:,:,3:4])
    # A sample gap (e.g. polar night) smoothly returns to annual rather
    # than replacing the sea with black, or a bright edge of drifting ice.
    ratio = np.log2((current + .0009) / (baseline + .0009))
    weight = np.clip(support * 2., 0., 1.)
    change = np.clip(ratio, -1.25, 1.25)*weight
    residual = np.concatenate((.5+change*.4,weight),axis=2)
    return planet.settle_poles(channel(resize(residual, HALF)))


def layers(offline):
    checksums = hashes()
    annual = spectrum(0, checksums, offline)
    base = resize(interpolate(annual),FULL)
    h,w = base.shape[:2]
    colour = np.empty((h,w,4),dtype="u1")
    colour[:,:,:3] = channel(np.sqrt(np.maximum(0.,base) / SCALE))
    colour[:,:,3] = channel(depths(offline))
    cycle = np.empty_like(colour)
    for k,month in enumerate(DATES):
        y,x = (k//2)*HALF[1],(k%2)*HALF[0]
        cycle[y:y+HALF[1],x:x+HALF[0]] = seasonal(month,annual,checksums,offline)
    return [planet.settle_poles(colour),cycle]


def pack(path, images):
    w,h = FULL
    profile = bc.BC7EncSettings.from_profile("alpha_basic")
    tables = texture_pack.srgb_luts()
    with path.open("wb") as stream:
        while h >= 4:
            for rgba in images:
                image = bc.RGBASurface(rgba.tobytes(),w,h)
                payload = bc.compress_blocks_bc7(image, profile)
                if len(payload) != w*h:
                    raise ValueError("Incorrect BC7 block count")
                stream.write(payload)
            if h==4: break
            images = [texture_pack.smaller(rgba,False,tables) for rgba in images]
            w,h = w//2,h//2


def verify(path):
    # Verify the actual compressed data, including the second layer and
    # mip order. Test colour relationships rather than a CPU-specific hash.
    w,h = FULL
    with path.open("rb") as stream:
        rgb,delta = [
            np.array(Image.frombytes("RGBA", FULL, stream.read(w*h), "bcn", (7,"BC7")))
            for _ in range(2)
        ]
        while h>4:
            w,h=w//2,h//2
            if len(stream.read(2*w*h)) != 2*w*h:
                raise ValueError("Truncated ocean atlas")
        if stream.read(1):
            raise ValueError("Unexpected bytes after ocean atlas")

    def sample(lat,lon):
        x,y = int((lon+180)*FULL[0]/360),int((90-lat)*FULL[1]/180)
        v = np.median(rgb[y-1:y+2,x-1:x+2],axis=(0,1))/255.
        return v[:3]**2*SCALE,2**(13*v[3])-1

    pacific,depth = sample(29,-150)
    mud,_ = sample(51.50,.78)
    clear,_ = sample(22.209,-159.72)
    if not (
        depth>2200 and .004<pacific[2]<.014 and pacific[2]>2*pacific[1]
        and clear[2]>2*clear[1] and mud[0]>5*clear[0] and mud[1]>mud[2]
        and 7 < np.std(delta[:,:,0:3]) < 76 and np.mean(delta[:,:,3])>80
    ):
        raise ValueError(f"Ocean probes failed {depth=} {pacific=} {clear=} {mud=}")
    print(f"{path.name}  {path.stat().st_size} bytes  {planet.digest(path)}")
    print(f"Pacific depth {depth:.0f} m, Kauai Blue/Green {clear[2]/clear[1]:.2f}, "
          f"Thames Green/Blue {mud[1]/mud[2]:.2f}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--offline",action="store_true",help="Use cached observations only")
    parser.add_argument("--verify",action="store_true",help="Validate the baked file and exit")
    args=parser.parse_args()
    if args.verify:
        verify(PACK)
        return
    CACHE.mkdir(parents=True,exist_ok=True)
    PACK.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=PACK.parent) as work:
        path = Path(work) / PACK.name
        pack(path,layers(args.offline))
        verify(path)
        path.replace(PACK)


if __name__ == "__main__":
    main()
