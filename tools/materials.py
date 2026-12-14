#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["numpy>=2,<3","ispc_texcomp==1.0.1","Pillow>=11,<14"]
# ///
"""Compile the selected CC0 scans into a mip-major array for Vulkan. See materials.md."""
import argparse
import hashlib
import subprocess
from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image

import texture_pack

ASSETS = ["worn_asphalt","concrete_pavement_02","brick_wall_02","sandstone_blocks_04","aerial_rocks_04","mossy_rock","forrest_ground_01","sparse_grass",
    "sand_02", "gravelly_sand", "painted_plaster_wall", "concrete_wall_001",
    "cobblestone_pavement", "floor_pavement", "clay_roof_tiles_02", "roof_slates_02"]
CACHE=texture_pack.DATA.parent/".build"/"materials"
HASHES=Path(__file__).with_name("materials.sha256")
SIDE=1024
OUTPUT=texture_pack.DATA/"surface.bc7.bin"
SIZE=2*len(ASSETS)*sum((SIDE>>z)**2 for z in range(SIDE.bit_length()-2))


def read(name,channel,digests):
    file=f"{name}_{channel}_1k.jpg"
    source=CACHE/file
    if not source.is_file():
        url=f"https://dl.polyhaven.org/file/ph-assets/Textures/jpg/1k/{name}/{file}"
        subprocess.run(["curl","--fail","--show-error","--silent","--location","--connect-timeout","7",
                        "--max-time","35","--max-filesize","4000000","--user-agent","FrogEngine/0.5 asset preparation",
                        url,"--output",source],check=True)
    if hashlib.sha256(source.read_bytes()).hexdigest()!=digests[file]:
        raise ValueError(f"Unexpected download {file}. Check this material before updating its digest.")
    with Image.open(source) as img:
        if img.size!=(SIDE,SIDE):
            raise ValueError(f"Unexpected dimensions {img.size} in {source}")
        return np.asarray(img.convert("RGB"),dtype=np.uint8)


def bake():
    CACHE.mkdir(parents=True,exist_ok=True)
    digests={file:digest for digest,file in (ln.split() for ln in HASHES.read_text().splitlines())}
    arrays=[]
    for name in ASSETS:
        albedo=read(name,"diff",digests)
        normal=read(name,"nor_gl",digests)
        roughness=read(name,"rough",digests)[:,:,0]
        arrays.append(np.dstack((albedo,roughness)))
        arrays.append(np.dstack((normal,np.full_like(roughness,255))))
    # Unorm array. Reduce the colour channels in linear space. Normals
    # and roughness remain linear. All slices of a mip are
    # contiguous so a single copy command can transfer an entire level.
    rgba=bc.BC7EncSettings.from_profile("alpha_basic")
    rgb=bc.BC7EncSettings.from_profile("basic")
    tables=texture_pack.srgb_luts()
    tmp=OUTPUT.with_suffix(".tmp")
    side=SIDE
    with tmp.open("wb") as packed:
        while side>=4:
            for i,layer in enumerate(arrays):
                color=i%2==0
                block=bc.RGBASurface(layer.tobytes(),side,side)
                packed.write(bc.compress_blocks_bc7(block,rgba if color else rgb))
                if side>4:
                    arrays[i]=texture_pack.smaller(layer,color,tables)
            print(f"{len(arrays)} layers at {side}x{side}, {packed.tell()/2**20:.2f} MiB",flush=True)
            side//=2
    if tmp.stat().st_size!=SIZE:
        raise ValueError(f"Invalid encoded array {tmp}")
    tmp.replace(OUTPUT)


if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify",action="store_true",help="Check the runtime pack without source downloads")
    if not parser.parse_args().verify:
        bake()
    if OUTPUT.stat().st_size!=SIZE:
        raise SystemExit(f"Invalid size {OUTPUT}")
    print(f"{OUTPUT.name} {SIZE:,} bytes, {hashlib.sha256(OUTPUT.read_bytes()).hexdigest()}")
