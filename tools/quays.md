# Urban quays

[Quays](../src/quays.cpp) draws retaining walls and riverside walks in the central reaches of Paris, London, Tokyo and New York. The water footprint comes from the [streamed vector tiles](vector_tiles.md). The renderer estimates the architecture. The photos below guided the profiles and colours and are absent from the runtime assets.

| Waterfront | Photo reference | Rendered details |
| --- | --- | --- |
| Seine | [HAROPA PORT, Port de Suffren, page 6](https://realestate.haropaport.com/appel_a_projets/42/telechargement/438/emplacement-unique-sur-le-port-de-suffren#page=6) | Pale limestone courses, quay stones, short iron bollards, timber fenders and a second wall where there is room behind the walk |
| Thames | [The Cultural Landscape Foundation, Victoria Embankment, photos 1 and 3](https://www.tclf.org/sites/default/files/2025-02/ThamesEmbankment_2000-05%2C2023.pdf#page=6) | High granite face with a tidal stain, projecting stone bands, parapet piers, iron lamp standards and a warm evening light |
| Sumida | [Tokyo Metropolitan Government, Sumida Terrace, page 6](https://www.kensetsu.metro.tokyo.lg.jp/documents/d/kensetsu/000028510#page=6) | Stepped concrete toe, paved promenade, dark posts and a light metal handrail |
| Hudson and East River | [NYCEDC, Esplanade and 107th Street Pier, page 7](https://edc.nyc/sites/default/files/2023-07/107%20Pier-BWW_Community%20Workshop%202_English.pdf#page=7) | Concrete decking, railings on footplates, fenders and occasional access ladders |

## How the bank follows the map

The [ground raster](../src/vector_ground.cpp) already merges water polygons and strokes into a 512-square mask. Marching squares traces its half-coverage contour after the merge, so coincident polygons do not produce extra walls. Each zoom 14 page owns the cells whose northwest samples it contains. The tracer reads the neighbouring rows and columns when they arrive. A shared gradient sets the direction at a page crossing. A missing neighbour extends the last available samples. It cannot create a dry edge across open water.

The tracer keeps short bends, limits the length and deviation of straight runs, and shortens a mitre before the adjoining paving would fold. It checks for open water 14 metres out, skips lake pixels and small closed rings, and narrows the walk around mapped roads and roofs. The 2.55 metre projection into the water covers the blended wet edge. The [riverbed](../shaders/riverbed.glsl) and [ground query](../src/city_stream.cpp) set the terrace and hydraulic datum. All block heights are relative to that datum.

Some elongated, low structures already occupy the water in the source data. When the centre and inset footprint samples are wet, the renderer wraps the outline in a dark pontoon skirt, rub rail and guardrails. This leaves the original building and [ferry routes](ferries.md) in place. Positions of individual lamps, rails, ladders and landing fittings are illustrative. The ground query follows the terrace, with no separate collisions for the fittings.

## Rendering and checks

The CPU caches contours per resident page and refreshes them when the key or its neighbourhood changes. The camera selects nearby spans within 3.5 km. Coping and steps stop at 1.7 km, small fittings at 840 m or closer. A [48-byte instance](../src/quays.hpp) supplies both edges of a solid to the [vertex shader](../shaders/quay.vert) for the main, reflection and shadow passes. The [fragment shader](../shaders/quay.frag) combines filtered joint lines, [local material scans](materials.md), runoff, wet staining and scene lighting. A missing scan pack leaves procedural masonry and paving.

The geographic windows and width tests are approximations. Some piers are narrower than a mask sample. A narrow inlet, small island or clipped terminal can lack a wall or fittings. Very steep ground can show through the rear of the walk. The tracer skips masks with over 8,192 crossing cells. The instance buffer holds up to 16,384 blocks per frame.

[Offline tests](../tests/quay_tests.cpp) cover curved and straight joins, page arrival and eviction, chart changes, tight corners, closed rings, pond exclusion, narrow channels, building clearance, floating and partly dry footprints, regional profiles and the output bound.

```sh
cmake --build .build/release --target quay_tests
ctest --test-dir .build/release -R '^quays$' --output-on-failure
```

For a visual check with the city pages installed, use these camera arguments in the normal viewer. The first position looks along the Seine walk. The second faces the South Bank near the London Eye from the river. The last two show the Sumida and East River guardrails at walking height.

```sh
--ground 48.8620442 2.2936735 5 199.7 -5 --fov 49
--ground 51.5036573 -0.1196368 3 54.6 -4 --fov 49
--ground 35.6690506 139.7806585 4.2 182.4 -5 --fov 49
--ground 40.7050176 -74.0012590 4 206.6 -5 --fov 49
```
