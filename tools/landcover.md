# Roads, land cover and canopy

The three charts measure 24,576 m on a side. Each uses the local east and south axes of the [Bay surface](bay_surface.md), with its own origin. The projection, canopy maxima and vegetation masks are calculated by [landcover.py](landcover.py). The counts in this table are from the local checkpoint bake.

| Chart | Centre in degrees | Crown records | Occupied 192 m groups |
|---|---|---:|---:|
| bay | 37.793, −122.433 | 189,935 | 5,827 |
| swiss | 46.55, 8 | 355,649 | 4,209 |
| fuji | 35.361, 138.727 | 3,368,188 | 14,833 |

```sh
for region in bay swiss fuji; do
    uv run tools/landcover.py --chart "$region"
    uv run tools/landcover.py --chart "$region" --verify
done
uv run tools/foliage.py
```

Run the Bay ground bake in [bay_pack.py](bay_pack.py) after producing the road and vegetation rasters, the [building footprints](city_buildings.md) and the surface layers. The ground mask includes water coverage, greenery, contact shade and the complement of streetlight intensity. The opposite polarity lets older RGB-only bakes decode as unlit.

## Reuse and reproducibility

Downloads and the 3 m and 6 m working rasters live in `.build/landcover/`. Use `--repack` to regenerate a chart from its working rasters. The Bay chart also needs its road mask. Use `--roads-only` to rebuild the street and light rasters. Refresh the Bay trees and rebake the roads and ground if the geometry changes. `--verify` checks order, density, unique source cells, canopy height bounds and the Bay road exclusion without downloading anything.

The optional `--cache PATH` accepts an existing flight-sim data directory. It reads compatible preprocessed records under `surface-cache/worldcover-2021`, `surface-cache/canopy-chm-v1` and `osm-cache/openfreemap/14` without updating them. The local build used this path and filled missing records from the public sources. The previous engine is not required. Preserve the inputs for identical results. The public street tiles in particular can change over time.

## Representation

- `data/<chart>.trees.bin` contains little-endian pairs of 32-bit words. The first word gives east and south coordinates in 16 bits each, with steps of 0.375 m from the northwest edge. The second stores height in quarter metres in bits 0–7, a conifer hint in bit 8 and deterministic variation above. Bits 13–15 estimate crown spread from neighbouring canopy. The GPU selects detail from three crown meshes using distance and apparent size. The [tree atlas](foliage.md) supplies colour and cutout coverage.
- Extraction uses local maxima in canopy height. A second pass in dense woods recovers smaller peaks in the gaps between dominant trees. Separate random samples break height ties and select conifers, so the rank of a peak no longer biases the local mix. A reproducible tie break and subcell offsets prevent regular rows. Land cover suppresses ice, water, cropland and bare rock. Bay roads exclude nearby tree centres. Heights and species are estimates. Some apparent crowns can be roofs or noise. The Salesforce Transit Center garden adds 243 more plants at runtime.
- `data/bay.roads.png` stores distance inside the roadway, offset by 12.8 m, and half-width, both in 0.1 m steps. It uses 135,351 mapped segments, excluding tunnels, bridges and negative layers. Width follows road class. Night illumination follows alternating kerbs at 32 or 41 m intervals, yielding 75,900 estimated sites in `data/bay.lights.png`. Actual fixture locations, intersection design, lane counts and signals can differ.

## Regional interpretation

The [growth profiles](../shaders/branches.glsl) approximate regional species through branch structure, crown spread, bark and leaf shape. The Bay prior draws on the [1993 Golden Gate Park inventory](https://sfrecpark.org/DocumentCenter/View/11716/D-Park-Landscape#page=13) and the [Presidio forest](https://presidio.gov/about/sustainability/creating-a-sustainable-forest). Mature stands mix spreading Monterey cypress, taller Monterey pine and pale, pendulous blue gum. The Swiss spires are narrower than the rounded Japanese conifers suggested by [hemlock and hinoki near Fuji](https://www.japan.travel/national-parks/parks/fuji-hakone-izu/see-and-do/hike-in-the-sea-of-trees/). The estimates describe a whole stand. The species and age of an individual tree are unknown.

## Sources

- [OpenFreeMap](https://openfreemap.org/quick_start/) and © [OpenMapTiles](https://openmaptiles.org/) provide vector tiles. Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The road and light rasters are derived from the transportation layer.
- Meta and World Resources Institute, 2024. [High Resolution Canopy Height Maps](https://registry.opendata.aws/dataforgood-fb-forests/), accessed 14 December 2026. Source imagery for CHM © 2016 Maxar. [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The bake pools neighbourhood maxima and converts the resampled heights into individual crown estimates.
- Zanaga et al., [ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221). © ESA WorldCover project 2021. Contains modified Copernicus Sentinel data (2021) processed by the ESA WorldCover consortium. [Data access and attribution](https://esa-worldcover.org/en/data-access), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The bake resamples the classes and combines them into masks.
