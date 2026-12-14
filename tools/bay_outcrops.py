#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = [
#   "laspy[lazrs]>=2.5,<3", "numpy>=2,<3", "pyproj>=3.6,<4", "scipy>=1.15,<2",
# ]
# ///
"""Recover rocky outcrops from an airborne survey, including water-classified stacks."""

import argparse
import math
import subprocess
from hashlib import sha256
from pathlib import Path

import laspy
import numpy as np
from pyproj import Transformer
from scipy import ndimage as nd
from scipy.spatial import cKDTree

ROOT = Path(__file__).resolve().parents[1]
LIDAR = ROOT / ".build/bathymetry/point/6259.laz"
SOURCE = "https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/6259/20160416_10SEG54154180.copc.laz"
DIGEST = "e751316d052b8b2425a66f6ac5785006fb2016812a82a4ff2077fa5a61f24288"
OUT = ROOT / "data/bay.outcrops.bin"
DEG = math.pi * 6371000 / 180
EAST = math.cos(math.radians(37.793)) * DEG
ORIGIN = (-7552, 1280)
N = 1024
STEP = 0.5


def points(offline):
    if not LIDAR.exists() and not offline:
        LIDAR.parent.mkdir(parents=True, exist_ok=True)
        tmp = LIDAR.with_suffix(".part")
        subprocess.run(["curl", "-fsSL", "--retry", "3", "--max-time", "90",
                        "--max-filesize", "20000000", SOURCE, "-o", tmp], check=True)
        if sha256(tmp.read_bytes()).hexdigest() != DIGEST:
            raise ValueError("Unexpected USGS coastal lidar tile")
        tmp.replace(LIDAR)
    if sha256(LIDAR.read_bytes()).hexdigest() != DIGEST:
        raise ValueError(f"Unexpected lidar source {LIDAR}")
    pts = []
    with laspy.open(LIDAR) as reader:
        crs = reader.header.parse_crs().to_2d()
        proj = Transformer.from_crs(crs, 4326, always_xy=True)
        for chunk in reader.chunk_iterator(400_000):
            # Class 9 includes stable ground that rises over 18 m above
            # the water. Select by local continuity, not the water label.
            c = np.asarray(chunk.classification)
            good = (c != 7) & (c != 18) & (chunk.z > 0.0) & (chunk.z < 38.0)
            lon, lat = proj.transform(chunk.x[good],chunk.y[good])
            x = (lon+122.433)*EAST - ORIGIN[0]
            z = (37.793-lat)*DEG - ORIGIN[1]
            keep = (x>0) & (x<420) & (z>0) & (z<N*STEP)
            pts.append(np.stack([x[keep],z[keep],chunk.z[good][keep]],axis=1))
    return np.concatenate(pts)


def smooth(a,b,x):
    t=np.clip((x-a)/(b-a),0.,1.)
    return t*t*(3.-2.*t)


def surface(p):
    # Fit only the detached stacks. Select high, contiguous patches in
    # the offshore corridor, then include the lower rock about each one.
    j,i = np.floor(p[:,1]/STEP).astype(int),np.floor(p[:,0]/STEP).astype(int)
    top=np.zeros((N,N))
    np.maximum.at(top,(j,i),p[:,2])
    groups,n=nd.label(nd.gaussian_filter((top>2.).astype(float),3.)>.22)
    islet=np.zeros_like(top,dtype=bool)
    for k,box in enumerate(nd.find_objects(groups),1):
        mask=groups[box]==k
        if mask.sum()<100 or box[1].stop*STEP>390:continue
        islet[box]|=mask
    if nd.label(islet)[1]!=6:
        raise ValueError("Unexpected number of outcrops")
    dist=nd.distance_transform_edt(~islet)*STEP
    keep=(dist[j,i]<9.) & (p[:,2]>.52)
    p=p[keep]
    # Preserve genuine steep faces but reject isolated birds, glints and
    # noise. The local 3-D neighbour test works on both sides of a cliff.
    nn=cKDTree(p).query(p,k=5)[0]
    p=p[nn[:,-1]<1.64]
    near=dist<12.
    z,x=np.where(near)
    samples=np.stack([(x+.5)*STEP,(z+.5)*STEP],axis=1)
    d,idx=cKDTree(p[:,:2]).query(samples,k=9)
    high=np.percentile(p[idx,2],83,axis=1)
    weights=np.exp(-np.square(d/np.maximum(.30,d[:,4:5]*.91)))
    avg=(weights*p[idx,2]).sum(1)/np.maximum(1.e-7,weights.sum(1))
    raw=np.zeros_like(top)
    # Interpolate only short gaps between scan tracks. Unobserved lower
    # faces slope down into the sea instead of bridging the channels.
    raw[z,x]=(.69*avg+.31*high)*(1.-smooth(.21,2.8,d[:,1]))
    raw*=1.-smooth(1.8,9.7,dist)
    raw=nd.gaussian_filter(raw,.49)
    ground=nd.binary_opening(raw>.58,iterations=2)
    raw*=nd.binary_dilation(ground,iterations=3)
    raw*=smooth(.21,.84,raw)
    raw=np.maximum(.0, raw - .11)
    # One group of returns lies beside the cliff. Isolate it with a
    # compact mask and leave the mainland DEM and buildings intact.
    x=(np.arange(N)+.5)*STEP
    z=x[:,None]
    off=1.-smooth(317.,349.,x)
    skerry=np.hypot((x-365.)/27.,(z-204.)/46.)
    off=np.maximum(off,1.-smooth(.67,1.13,skerry))
    weight=off*smooth(.5,17.,np.minimum.reduce([np.broadcast_to(e,top.shape) for e in (x,z,512.-x,512.-z)]))
    raw*=smooth(.0,.48,weight)
    return raw,weight


def encode(height,weight):
    dry=height>.26
    distance=(nd.distance_transform_edt(~dry)-nd.distance_transform_edt(dry)
              -np.where(dry,-.5,.5))*STEP
    distance=nd.gaussian_filter(distance,.94)
    # Integrate the occluded part of the upper hemisphere. Preserve sky
    # visibility on cliff tops and contrast inside cracks and narrow gaps.
    sky=np.zeros_like(height)
    for a in np.arange(16)*math.pi/8:
        high=np.zeros_like(height)
        for step in (1,2,4,7,11,17,28,44,72):
            dz,dx=round(math.sin(a)*step),round(math.cos(a)*step)
            delta=np.roll(height,(dz,dx),(0,1))-height
            high=np.maximum(high,(delta-.094)/(math.hypot(dx,dz)*STEP))
        sky+=1.-high/np.sqrt(1.+high**2)
    sky/=16
    layers=np.stack([height/32.,(distance+48.)/128.,sky,weight],axis=-1)
    return np.rint(np.clip(layers,0.,1.)*65535.).astype("<u2")


def verify(field):
    h,d,sky,w=(field.astype(float)/65535.).transpose(2,0,1)
    h*=32.
    if w[0].max()!=0 or w[-1].max()!=0 or w[:,0].max()!=0 or w[:,-1].max()!=0:
        raise ValueError("Missing survey feather")
    if not (14.5<h[:400,:400].max()<17 and 17<h[400:,:510].max()<20.):
        raise ValueError("Expected two high outcrops")
    if np.any(d[h>2.]>=.39) or np.any(sky<0) or np.count_nonzero(h>2)<14000:
        raise ValueError("Invalid signed distance or height coverage")
    print("North and south peaks", round(h[:400,:400].max(),2),round(h[400:,:510].max(),2),
          "metres, survey SHA-256",sha256(field.tobytes()).hexdigest())


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("--offline",action="store_true")
    p.add_argument("--verify",action="store_true")
    opts=p.parse_args()
    if opts.verify:
        return verify(np.fromfile(OUT,"<u2").reshape(N,N,4))
    field=encode(*surface(points(opts.offline)))
    verify(field)
    path=OUT.with_suffix(".tmp")
    field.tofile(path)
    path.replace(OUT)


if __name__=="__main__":main()
