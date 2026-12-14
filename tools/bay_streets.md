# San Francisco streets and plazas

The optional `data/bay.streets.bin` file keeps the centre lines that disappear when the [road mask](landcover.md) is rasterized. [Terrain shading](../shaders/bay_street_material.glsl) and [local traffic](bay_mobility.md) read the same segment IDs, travel directions, curb offsets and junctions. A pack without the catalogue still displays the baked roads. A catalogue without the name dictionary still supports paving and traffic.

## Baking and checking

Run from the repository root. The normal bake downloads the OpenFreeMap manifest and the zoom 14 vector tiles into `.build/bay-streets/`. The offline bake requires those files to be present. Save that directory to reproduce an earlier input release, or point `--cache` at a copy.

```sh
uv run tools/bay_streets.py
uv run tools/bay_streets.py --verify
uv run tools/bay_streets.py --offline --output .build/bay-streets/repeat.bin
cmp data/bay.streets.bin .build/bay-streets/repeat.bin
ctest --test-dir .build/release --output-on-failure -R '^(bay_streets|bay_mobility|landmarks)$'
```

The [baker](bay_streets.py) verifies the new file before replacing the target. Use `--no-names` to omit lettering. The online source changes over time. If you refresh it, check the [Bay masks and lights](landcover.md) and [street trees](bay_trees.md) against the same streets before publishing a pack.

The checkpoint bake used 196 tiles from `20261122_124456_pt`. Its input digest is the SHA-256 of the concatenated binary SHA-256 values of the cached tile bodies in the baker's traversal order.

| Check | Checkpoint |
| --- | --- |
| Tile digest | `8200e740899ff092403a40b4df8bb62ee1caade2316d06159c4a3e200f9ad1c2` |
| Catalogue SHA-256 | `1284aa464af279c39aabe271704c20a0b136c3189d78218e0906e42377404c3a` |
| Size | 7,659,856 bytes |
| Source segments and split records | 103,774 and 113,127 |
| Intersection approaches | 34,936 |
| Distinct names and named segments | 3,019 and 54,599 |
| Occupied pages and segment references | 1,772 and 818,160 |
| Candidates per occupied cell, median / 99th percentile / maximum | 2 / 14 / 49 |

## Interpreting the map

The catalogue uses the [Bay metre chart](bay_surface.md) with positive X east and positive Z south. Tile aprons are clipped to the tile boundary. The transportation layer supplies geometry, class, direction and access. The baker skips bridges, tunnels and negative layers, reverses negative one-way paths and keeps restricted access for the traffic solver. Widths follow the existing class estimates in [landcover.py](landcover.py).

At least three eligible street arms and a transverse direction are needed for an intersection approach. A break between tiles or a bend in a polyline alone cannot trigger a crosswalk. The reach of each approach depends on the width and angle of the crossing street. The paint style, slab sizes, parking bays, curb wear, drains and utility covers are inferred. The exposed curb face is a projected shading detail. It does not change collision height.

Street names come from the transportation name layer. A candidate must fit the mapped class, line direction and nearby points on both sides of the midpoint. The baker leaves unmatched and ambiguous segments unlabelled. It uses uppercase printable ASCII, common suffix abbreviations and a maximum of 19 characters. The [lettering shader](../shaders/bay_street_names.glsl) uses the HUD glyphs for both stamped sidewalk lettering and signs.

The close surface uses [scanned materials](materials.md) when present. Thin joints, road markings and gutter edges are filtered along their two projected axes. The shader fades back to survey imagery over 370–1,280 m of viewing distance and 2.6–12 m of ground footprint. At close range the [terrain sampler](../shaders/terrain_height.glsl) interpolates the four nearest elevation samples in floating point to keep painted edges straight on devices that quantize filtered heights to decimetres.

## Ferry Building approach

[Harry Bridges Plaza](../shaders/bay_street_ferry.glsl) has its own local frame, shared with the [terminal](../src/ferry_terminal.cpp) and [plaza models](../src/ferry_plaza.cpp). The clock is the origin. Positive X runs southeast along the hall and positive Z runs inland. The site uses pedestrian and grass polygons, track lines, street-tree positions and the downtown image for registration. The crosswalks in front of the clock and at the foot of Market meet actual mapped footpaths. The inset grass beds also control grass placement.

The granite paving, track grooves, tactile edges, bicycle paint, clay setts, light towers, canopies and bollards approximate the photographed site. The stations and wires are static. Dimensions and colours are estimates except where the sources give measurements. The landscaping and furnishings in photographs from different years can differ.

## Visual checks

These views use the baked Bay data and a release build. Inspect the curb from both directions and compare the approaching plaza with the overhead survey. The last view should retain the broad aerial appearance.

```sh
.build/release/frog --offline --ground 37.77611973 -122.43289075 1.68 191 -21 --hour 15.5 --fov 64
.build/release/frog --offline --ground 37.77570704 -122.43281679 1.44 -99.0701 -58 --hour 14.5 --fov 48
.build/release/frog --offline --ground 37.79511097 -122.39415722 1.72 53 -7 --weather overcast --hour 12.1 --fov 61
.build/release/frog --offline --ground 37.79509163 -122.39420983 174 53.75 -88 --hour 14.2 --fov 53
.build/release/frog --offline --ground 37.77575101 -122.43352350 2200 44 -69 --hour 17.1 --fov 52
```

## File layout

All offsets are little-endian 32-bit word indices from the start of `BST1`. The [loader](../src/bay_streets.hpp) limits this prefix of storage binding 35 to 8 MiB and validates record lengths, indices and lookup ranges before upload. The [shader lookup](../shaders/bay_streets.glsl) uses one cell per shaded point. CPU queries collect unique candidates over a rectangular range.

| Region | Contents |
| --- | --- |
| Header | Eight words for magic, total words, segment count, directory start, first page, reference pool start, cell pitch and page side |
| Segment | Five words for signed X and Z in 1/32 m, two signed 16-bit offsets in 1/32 m, style and intersection metadata |
| Style | Half-width in decimetres, four class bits, one-way and restricted-access flags, and 16 bits of phase in 1/64 m |
| Intersection metadata | Two bytes for approach reach in decimetres and a 16-bit seed |
| Optional `NAM1` | Magic and name count, two 16-bit IDs per word, then 20 bytes per name. Zero is unlabelled. Each record begins with its length and is padded with zeroes |
| Directory | A 64 × 64 array of offsets. Zero denotes an empty 384 m square |
| Page | 257 consecutive offsets delimiting 16 × 16 cell lists, each cell 24 m square |
| Pool | Zero-based indices into the segment records |

## Data and visual references

The derived street database uses [OpenFreeMap](https://openfreemap.org/quick_start/) vector tiles, © [OpenMapTiles](https://openmaptiles.org/) and © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/). Keep the data credits with exported imagery and distributed packs. The following photographs and drawings were used for visual comparison only.

- [Steiner Victorians](https://commons.wikimedia.org/wiki/File:Steiner_Victorians.jpg) and [974 Valencia](https://commons.wikimedia.org/wiki/File:974_Valencia_St.,_San_Francisco.jpg) show driveway cuts, sidewalk tones and asphalt wear.
- [SFMTA daylighting](https://www.sfmta.com/getting-around/walk/pedestrian-improvements-toolkit/daylighting) and [raised crosswalks](https://www.sfmta.com/getting-around/walk/pedestrian-improvements-toolkit/raised-crosswalks) show corner treatment and crossing paint.
- [Public Works curb ramp drawing](https://sfpublicworks.org/sites/default/files/3504-55017.PDF) and [KQED's account of sidewalk names](https://www.kqed.org/news/11895704/why-are-street-names-stamped-into-san-francisco-sidewalks) informed the grooves and stamped lettering.
- [SF Planning's approach photo](https://commissions.sfplanning.org/hpcpackets/2014-001363COA.pdf#page=26), [the view from Steuart Tower](https://commons.wikimedia.org/wiki/File:Embarcadero_from_Steuart_Tower_1.JPG) and [the plaza facing inland](https://commons.wikimedia.org/wiki/File:PoSF_-_panoramio.jpg) show the inlays, shelters, posts and granite spheres.
- [The light sculptures](https://commons.wikimedia.org/wiki/File:Light_cannons_in_San_Francisco.jpg) and the [San Francisco Chronicle account](https://www.sfgate.com/entertainment/article/paving-the-way-harry-bridges-plaza-will-provide-3240117.php) give their profiles and 65-foot height.
