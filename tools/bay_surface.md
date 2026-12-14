# San Francisco surface

Run `uv run tools/bay_surface.py` at the repository root with [uv](https://docs.astral.sh/uv/) and curl installed. The script downloads the sources, projects them into the engine’s chart, writes four files in `data/` and checks the result. The initial source cache takes about 1.22 GiB. The four generated files total about 115 MiB.

| File | Size | Spacing | Format |
|---|---|---|---|
| `bay.h16.bin` | 4,096 × 4,096 | 6 m | Unsigned little-endian 16-bit height in decimetres |
| `bay.water.bin` | 4,096 × 4,096 | 6 m | Unsigned 8-bit water coverage from 0 on land to 255 on water |
| `bay.jpg` | 8,192 × 8,192 | 3 m | RGB aerial photograph |
| `downtown.jpg` | 8,192 × 8,192 | 0.5 m | RGB aerial photograph |

All rasters are north-up and sampled at pixel centres. The chart origin is 37.793° N, 122.433° W. East is positive x and south is positive z. For longitude and latitude differences in radians, use `x = 6371000 × cos(37.793°) × Δlon` and `z = −6371000 × Δlat`. The three Bay rasters cover the same 24,576 m square around the origin. The downtown square spans 4,096 m around (3,000 m, 300 m). Both JPEGs use quality 94 and 4:4:4 chroma.

## Rebuilding and checking

- `uv run tools/bay_surface.py --verify` checks the grids and JPEGs without contacting a data service. It samples ten locations including the bridge spans, Twin Peaks, Lake Merced and a covered reservoir. It compares a 1,200 m patch in both photographs to catch shifts in the downtown inset.
- `uv run --offline tools/bay_surface.py --offline` also rebuilds the layers from the source cache. This needs the Python dependencies already cached. The reference bake gave 59.48% water coverage and a 0.9963 brightness correlation between the two downtown views.
- Each completed download is cached in `.build/bay-surface/sources/`. A retry reuses finished files. The script requests a [public read token](https://planetarycomputer.microsoft.com/docs/concepts/sas/) for missing photographs. It reads the required overview levels from cloud-optimised TIFFs in ranges of up to 16 MiB, plus the native image for downtown. Many of the cached TIFFs contain only their header and overview data.
- A SHA-256 digest pins the filenames and bytes of all 55 cached inputs. A mismatch can indicate a damaged cache or a republished survey. Keep the old cache separate when checking against a fresh download.

## Coastal detail

The optional [coast and lidar packs](bay_coast.md) add effective depths, wave exposure, a graded beach and the individual Seal Rocks. The outcrops use above-water returns that a water-class filter would discard. The engine keeps the original height file intact.

## Runtime textures

After preparing the [building volumes](city_buildings.md) and [roads and canopy](landcover.md), run `uv run tools/bay_pack.py`. The renderer reads BC7 mip chains for the two aerial layers and the four independent channels of the ground mask. Streets use BC5. A 4,096 × 4,096 R16 skyline surface stores roof elevations and facade signatures for reflections in nearby glazing. Run `uv run tools/bay_pack.py --verify` to check lengths, mip offsets and skyline coverage. The JPEG files, water mask and working PNGs stay out of the desktop packages.

The optional `uv run tools/bay_detail.py` fetches 41 additional byte ranges (335.9 MiB) for selected flight areas. SHA-256 checks the input ranges. A single 8,192 × 8,192 BC7 atlas holds 64 cells, each 864 m square at 0.9 m per texel, with 32 pixels of padding on all sides. A 1,024-byte lookup table precedes the mip chain. The atlas takes 85.3 MiB at runtime. A missing cell falls back to the 3 m image. The reference bake checked 62 sufficiently varied cells against the larger mosaic and measured a minimum brightness correlation of 0.9986.

Use `uv run tools/bay_detail.py --verify` for a local length and page table check. Use `uv run --offline tools/bay_detail.py --offline` to rebuild from cached byte ranges. Each rebuild removes its temporary expanded TIFFs.

## Data and limitations

**Aerial imagery** comes from USDA Farm Service Agency’s [National Agriculture Imagery Program](https://catalog.data.gov/dataset/national-agriculture-imagery-program-naip-imagery), photographed May 20 and 29, 2024. The [Microsoft Planetary Computer collection](https://planetarycomputer.microsoft.com/api/stac/v1/collections/naip) names USDA as licensor and Esri and Microsoft as processors. USDA marks NAIP as public domain. The host’s collection metadata has a different label, `proprietary`. The local bake uses 25 sheets and keeps the source archive out of the runtime package. Each sheet has a 0.6 m nominal sample spacing in NAD83 / UTM zone 10N. The regional mosaic uses 2.4 m overviews. Downtown resamples the 0.6 m source. Shadows, displaced roofs, vehicles and differences between flight lines remain in the photographs. Unphotographed offshore corners use a constant blue-green colour.

**Terrain** uses the USGS [3DEP bare-earth lidar DEMs](https://data.usgs.gov/datacatalog/data/USGS%3A77ae0551-c61e-4979-aedd-d797abdcde0e). The bake resamples 4 m overviews of 24 one-metre sheets in NAD83 / UTM zone 10N, including the San Francisco B23 project. Newer surveys take priority where they overlap. Gaps such as Brooks Island use a coarser overview of the August 2025 [one-third arc-second sheet](https://prd-tnm.s3.amazonaws.com/StagedProducts/Elevation/13/TIFF/historical/n38w123/USGS_13_n38w123_20250826.tif). The lidar elevations use NAVD88. The engine treats this as approximate sea-level height, sets marine water to zero and gives exposed ground a minimum elevation of 0.3 m. It applies no tide or local geoid model.

**Water** starts with the U.S. Census Bureau’s [2025 TIGER/Line](https://www.census.gov/geographies/mapping-files/time-series/geo/tiger-line-file.2025.html) area water polygons for Alameda, Contra Costa, Marin, San Francisco and San Mateo counties. Green and near-infrared brightness and the local relief refine the coast. The imagery check also excludes covered reservoirs. Each accepted inland water body takes its median ground elevation. Four 3 m samples contribute to each 6 m coverage value. Narrow piers, small ponds and shorelines in deep shadow may differ from the photograph.
