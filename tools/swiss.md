# Optional Swiss Alps detail

Run `uv run tools/swiss.py` at the repository root with curl and [uv](https://docs.astral.sh/uv/) available. The script prepares a higher-detail inset for the [Alpine base map](alps.md) over the Eiger, Jungfrau and upper Aletsch Glacier. The base map and the inset share the same origin and axes.

| File | Format | Size |
|---|---|---|
| `data/swiss.rgba.bin` | North-up sRGB orthophoto, opaque RGBA8 | 64 MiB |
| `data/swiss.h16.bin` | North-up terrain in whole metres, unsigned little-endian 16-bit | 32 MiB |

Each file is a 4,096 × 4,096 raster covering 24,576 m square at 6 m spacing. Use UV = (0.5 + x / 24576, 0.5 + z / 24576) for local x east and z south. The source orthophoto and height tiles both have about 3.28 m spacing here. The bake uses Lanczos filtering on the colour and a weighted linear filter on the elevations to avoid ringing at cliffs. Terrain surveys and glacier extents differ between this inset and the base map, so blend toward the base map near the edge.

## Match the regional map

At altitude the renderer blends the inset into a 128 km chart. To preserve moraine lanes, rock and snow detail through that transition, use the regional option after preparing the Alps.

```sh
uv run tools/alps.py
uv run tools/swiss.py --regional
uv run tools/swiss.py --verify --regional
uv run tools/texture_pack.py alps swiss
```

This option rebuilds `data/alps.rgba.bin` from the original local EOxCloudless tiles and 256 SWISSIMAGE tiles at zoom 12. The extra SWISSIMAGE ranges total about 6 MiB. The [Alps cache](alps.md) and `data/alps.h16.bin` must already exist. The command blends the surveys on the main divide, keeps more satellite colour in the foothills and returns to the satellite mosaic before the chart boundary. Both height maps and the inset imagery are unchanged. Running `alps.py` again restores the satellite-only chart. Repack both colours after changing the inputs.

Verification checks the Alpine reference sites and the fraction of pixels with all channels at or above 245 around the summit area. In the central 22.5 km, the fraction falls from about 20% in the 2016 satellite pass to under 0.1% in the blended survey. This check detects lost highlight detail without pinning one edition of the photographs.

## Downloads and checks

The script reads small byte ranges from two PMTiles archives. The initial extraction used 18.5 MiB of imagery and 37.2 MiB of elevation tiles plus archive indexes. It issues at most two requests at a time, limits each read to 4 MiB and refuses data extracts larger than 80 MiB per source. It never requests the full archives.

- `uv run tools/swiss.py --verify` checks the completed rasters, central snow cover and three peak elevations.
- `uv run tools/swiss.py --offline` rebuilds from the local source cache. uv still needs the Python dependencies already installed or cached.
- The cache in `.build/swiss/` retains each archive's ETag to prevent an update mixing incompatible byte ranges. A 412 response after a partial download means the source archive changed. Move that source's cache directory aside and rerun the initial command to obtain a consistent edition.

## Data credits

**SWISSIMAGE and swissALTI3D © Federal Office of Topography swisstopo.** The [swisstopo open data conditions](https://www.swisstopo.admin.ch/en/conditions-geodata) require credit when sharing these data or derived views.

The orthophotos come from the Swiss federal [SWISSIMAGE offline archive](https://docs.geo.admin.ch/download-data/stac-api/pmtiles.html), level 15 for the inset and level 12 for the optional regional blend. The [swissALTI3D terrain](https://www.swisstopo.admin.ch/en/height-model-swissalti3d) is provided through [Mapterhorn](https://mapterhorn.com/data-access/), level 14, with [source credits](https://mapterhorn.com/attribution/). Both products are cropped and reprojected into the engine's local grid.
