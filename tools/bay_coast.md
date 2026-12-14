# San Francisco coastal water and cliffs

The [ocean](ocean.md) uses two optional surveys alongside the [Bay surface](bay_surface.md). The first provides effective water depth and exposure to Pacific swell across the Bay chart. The second restores the individual Seal Rocks off Point Lobos. Both use the same chart coordinates in CPU ground queries and Vulkan.

## Preparation

From the repository root, first bake the main Bay surface. Then run

```sh
uv run tools/bay_coast.py
uv run tools/bay_outcrops.py
```

Each script checks its input against a SHA-256 digest, keeps the source in `.build/bathymetry/`, and replaces its output after checking the result. Pass `--offline` to use cached source files or `--verify` to check just the runtime pack. The two files together take 24 MiB before GPU mipmaps. They can be omitted independently.

| Pack | Grid | Channels |
| --- | --- | --- |
| `bay.coast.bin` | 2048 × 2048, 12 m, RGBA8 | Signed shore distance encoded as (256 R + G) / 64 − 128 metres, depth of 64 (B/255)² metres and exposure A/255 |
| `bay.outcrops.bin` | 1024 × 1024, 0.5 m, little-endian RGBA16 | Normalized channels, metres above the water plane 32 R, signed shore distance 128 G − 48 m, visible sky fraction B, weight A |

Distances are positive offshore. The outer survey spans the chart. Its distance uses two bytes, interpolated in float before decoding to avoid a four-metre jump on drivers that round filtered bytes individually. The inner survey starts at (−7552, 1280) m, measured east and south from the Bay origin. Its edges taper back to the surrounding six-metre grid.

## What the surveys control

[Bay coast preparation](bay_coast.py) projects the NOAA digital elevation model onto the local grid. It reconciles the surveyed seabed with the separate water mask and smooths the shallowest region to account for registration and datum differences. The visible coast casts a swell shadow into the Bay. Exposure is the weighted fraction of 35 rays aimed west through unobstructed water. A local wind can still raise chop in a sheltered channel.

At Ocean Beach the shoreline cuts sharply from water to the lidar grid. The [loader](../src/coast.cpp) grades low, exposed samples towards sea level at 0.0389 m/m, within the range reported by the [USGS Ocean Beach swash study](https://www.usgs.gov/publications/swash-zone-characteristics-ocean-beach-san-francisco-ca). [Breakers](../shaders/shoreline.glsl) slow as the water shoals. The depth limits crest height. A shared moving edge drives the wet sand, thin foam and wash. Off Point Lobos the incoming fronts pass between the stacks while local depths control where they break.

[Seal Rocks preparation](bay_outcrops.py) reads the point cloud before filtering water. Many returns on the outcrops carry the water classification, even up to 16 m above the ocean. The bake isolates six persistent elevated groups, rejects isolated returns by three-dimensional neighbour distance, interpolates gaps between flight lines and estimates local sky visibility in 16 directions. The northern and southern high points in the resulting surface are about 15.9 m and 18.5 m. Both the camera and the displaced terrain sample the same heights. This representation cannot recover overhangs or the undersides of natural arches. The stone grain, white deposits, wetness and foam are inferred.

These surveys were acquired in different years. Elevations are approximate relative to the engine's fixed sea level. The wave and wash model has no tidal prediction, current solver or navigation accuracy.

## Check the result

Build the `coast_tests` target and run `ctest --test-dir .build/release -R '^coast$' --output-on-failure`. With the packs present it checks the inlet, harbour, open ocean, beach, both summits and the water between the rocks.

| View | Command |
| --- | --- |
| Incoming surf and wet sand | `./run.sh --offline --ground 37.757 -122.511401 1.62 191 -16 --fov 66 --hour 12.2 --weather clear --time 9` |
| Seal Rocks | `./run.sh --offline --ground 37.77666 -122.51485 2.1 330 2 --fov 17 --hour 9.3 --weather fair --time 9` |
| Coast from the north | `./run.sh --offline --ground 37.78114 -122.51474 54 192 -8 --fov 26 --hour 16.3 --weather fair --time 10.5` |

Compare the [wash on wet sand](https://commons.wikimedia.org/wiki/File:Waves_ot_ocean_beach.jpg), [Ocean Beach from the south](https://commons.wikimedia.org/wiki/File:Ocean_Beach-San_Francisco.jpg), [Seal Rocks at low tide](https://commons.wikimedia.org/wiki/File:2017_Seal_Rocks_at_low_tide_1.jpg), and [the view from the north](https://commons.wikimedia.org/wiki/File:Seal_Rocks_and_Cliff_House_big.jpg). The photographs are visual references and are excluded from the packs.

## Data credits

NOAA National Geophysical Data Center. 2010. [San Francisco Bay, California 1/3 arc-second NAVD 88 Coastal Digital Elevation Model](https://www.ncei.noaa.gov/metadata/geoportal/rest/metadata/item/gov.noaa.ngdc.mgg.dem:741/html). NOAA National Centers for Environmental Information. Accessed 14 December 2026. The script reads a bounded subset of the published elevation grid through OPeNDAP.

U.S. Geological Survey, [2016 USGS West Coast El-Nino Lidar (WA, OR, CA)](https://www.fisheries.noaa.gov/inport/item/48222). Distributed by NOAA Office for Coastal Management, Digital Coast. The bake uses [the 16 April 2016 tile 10SEG54154180](https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/6259/20160416_10SEG54154180.copc.laz) with GEOID18 heights.
