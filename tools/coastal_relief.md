# Nā Pali Coast

Press **F7** to fly the northwestern shore of Kauaʻi. The route runs for 190 seconds. It starts above Honopū Beach, descends beside the cliffs, turns towards Kalalau Valley, crosses a ridge and climbs offshore. The sun moves from late morning to late afternoon during the flight.

```sh
uv run tools/city_starter.py napali
uv run tools/coastal_relief.py
uv run tools/coastal_relief.py --verify
./run.sh --offline --view 16 --date 2025-05-29
```

The first command installs the terrain and city pages. The second produces an optional `data/coastal-relief.bin`, about 68 MiB. It takes a single NOAA elevation tile, plus five bands from each of six Sentinel-2 passes. The bake checks input digests, georeferencing and output checksums. With the inputs in `.build/kauai` you can rebuild without a network connection using `uv run --offline tools/coastal_relief.py --offline`.

## How the coast is drawn

[Elevation preparation](coastal_relief.py) preserves local mean sea level across the beach. The [surface mosaic](coastal_reflectance.py) uses red, green, blue and near-infrared reflectance, plus the scene classification. The six passes cover 2 and 17 May, 16 July, 25 August and 4 and 24 September 2025 in grid square 4QDK. Each contributes usable ground pixels to a median after masking clouds and estimating the effect of slope, aspect, vegetation and the sun position at acquisition. Gaps fade into the regular satellite layer.

The FCB2 file indexes 256 × 256 pages at Web Mercator zooms 10–15. The header gives the page count, file size and index CRC32. Each 24-byte index entry gives the tile key, offset, length and CRC32 of a zlib block. The block holds two byte planes of row-wise elevation differences, coverage, RGB and optical confidence. Heights are unsigned 16-bit values with six units per metre and zero elevation at code 2048. The worker also accepts earlier FCB1 blocks with just the first three planes.

The [tile worker](../src/tile_io.cpp) blends the survey into the regular terrain on load, keeping disk caches independent of local packs. The surface mesh stops at sea level. When no source void remains, the height texture keeps the signed values and alpha carries survey coverage. Both the CPU and the GPU interpolate the same 16-bit samples before clipping dry ground at sea level. The [water shader](../shaders/planet_water.glsl) uses this depth and its derivatives to place the breakers, attenuate bottom colour and vary the suspended foam. At the survey boundary the water fades into the [global ocean](ocean.md). [Estimated sand banks](shallow_banks.md) and [woodland cover](canopy_tiles.md) use separate optional packs.

## Checking the result

The [reference helicopter photograph](https://commons.wikimedia.org/wiki/File:Na_Pali_Coast_taken_from_Helicopter.jpg) informed the opening shot. For a close framing use `--size 1280x960 --view 16 --date 2025-05-29 --time 0`. The camera is near 22.175328° N, 159.662872° W at 507 m. Orientation and lens are estimated against the shoreline. The weather is simulated and the satellite colours span several seasons. Tide, waves and tree locations can differ from the photograph.

To compare surface winds, try `--wind 40 6.69` and `--wind 320 4.11`. The [Iowa Environmental Mesonet archive](https://mesonet.agron.iastate.edu/request/download.phtml?network=HI_ASOS) has METARs for Līhuʻe (PHLI) and Kekaha (PHBK). Nearby reports at 21:53 and 21:51 UTC on 29 May 2025 recorded winds from 040° at 13 knots and 320° at 8 knots respectively. The image timestamp was 21:34 UTC. Local flow at the bay is uncertain. The renderer estimates the colour of exposed beach sand where the satellite samples also contain surf and uses a separate wet substrate for small mapped streams.

`--verify` decompresses every page, checks the directory and samples the seabed, slopes and high forest. The `tile_io` test checks survey merging and corruption recovery without local data. The survey and the rendered scene are unsuitable for navigation.

## Data credits

CIRES at the University of Colorado Boulder. 2014. [Continuously Updated Digital Elevation Model, 1/9 arc-second bathymetric-topographic tiles](https://doi.org/10.25921/ds9v-ky35). NOAA National Centers for Environmental Information. [Hawaiʻi tile n22x25 w159x75, 2021 v1](https://chs.coast.noaa.gov/htdata/raster2/elevation/NCEI_ninth_Topobathy_Hawaii_9428/tiles/ncei19_n22x25_w159x75_2021v1.tif). Accessed 14 December 2026.

Contains modified Copernicus Sentinel data 2025. Sentinel-2 Level-2A surface reflectance and scene classification distributed through the [Sentinel-2 cloud-optimized GeoTIFF collection](https://registry.opendata.aws/sentinel-2-l2a-cogs/). Source windows are pinned by [SHA-256](coastal_reflectance.sha256).
