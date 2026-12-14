# Streamed city geometry

The [tile reader](../src/tile_io.cpp) loads zoom 14 Web Mercator XYZ pages from the starter pack, disk cache or OpenFreeMap. It checks the compressed data and passes uncompressed [Mapbox Vector Tile](https://github.com/mapbox/vector-tile-spec/blob/master/2.1/README.md) bytes to [decodeVectorTile](../src/vector_tile.cpp) on a worker. The [result](../src/vector_tile.hpp) uses metres east and south from the geographic tile centre. The renderer supplies local terrain elevation.

## Source and attribution

[OpenFreeMap](https://openfreemap.org/) · [© OpenMapTiles](https://www.openmaptiles.org/) · Data from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/).

Keep the [source attribution](https://openfreemap.org/quick_start/) visible when showing the map. The service advertises its current tile template in [planet TileJSON](https://tiles.openfreemap.org/planet). The [starter tool](city_starter.py) stores a bounded route sample under `data/vectors/14/x/y.city`. Run `uv run tools/city_starter.py paris --list` to inspect the selection or `uv run tools/city_starter.py paris --verify` to check the local vector and terrain files.

## Reading the scene

- [Footprints](../src/vector_buildings.cpp) use the building layer, including visible parts with different minimum heights. Each exterior gets a stable key from its world coordinates and base height. A single source feature can contain hundreds of unrelated buildings. The decoder joins courtyard walls into one vertex loop, clips ears for the roof and reuses the district draw bins. For buffers extending 64 units beyond a 4096-unit tile, one neighbour usually owns the whole footprint. Buildings too wide for either buffer split at the boundary. Source simplification can still leave small seam differences.
- [OpenMapTiles derives its render heights](https://github.com/openmaptiles/openmaptiles/blob/master/layers/building/building.sql#L100-L101) from heights, storey counts and a 5 m default. The renderer uses supplied heights and estimates missing ones from footprint area and region. An uncoloured group at 5 m with no raised base also receives estimates. A single 5 m building keeps that height. Grouped structures surrounded by mapped water retain their 5 m roofline without gables or rooftop equipment. Some moorings, kiosks and pier structures share this source category.
- [Bridges](../src/vector_bridges.cpp) use mapped deck polygons where possible, otherwise elevated road, path and rail lines that cross water. A span stores its endpoints, full width, layer and approximate clearance. Clearance starts at 7 m and rises 5 m per extra layer. Short dry approaches can continue around bends. Flag bits 0–2 mark rail, motorway and footpath use. Bits 3–4 mark dry beginning and ending points suitable for ramps. Shared joints and tile cuts stay level.
- [Ground coverage](../src/vector_ground.cpp) is a north-up 512 × 512 linear RGBA8 texture. Red marks roads and paved areas, green water, and blue vegetation. Alpha starts at 128, falls near building walls and rises at streetlights. Tree candidates use a deterministic jittered grid, with denser coverage in woods than on grass. Roofs, roads, water, sports fields and mapped airfields exclude trees.

Facades, roof details, tree positions, lights, inferred heights and bridge clearances are visual estimates. The source can omit structures or group several types of objects together. These approximations matter for synthetic imagery, especially if a downstream task needs accurate object classes or ground truth dimensions.

## Limits and checks

The decoder bounds each input to 8 MiB, 128 layers, 800,000 source vertices and a fixed geometry work budget. Corrupt wire data and excessive work raise `std::runtime_error`. Individual degenerate footprints or outlines beyond the largest 1,024-point draw bin can still contribute to coverage. Dense tiles favour large silhouettes when the output reaches 16,384 buildings, 98,304 points or 245,760 indices. The renderer reserves up to 32,768 trees and 2,048 bridge spans per page.

The [offline test](../tests/vector_tile_tests.cpp) builds small wire fixtures in memory. It checks projection, ownership, courtyard area, source heights, masks, tree placement, bridges, dense-page limits and malformed input. In a build configured with testing enabled, run `ctest --test-dir .build/release -R '^vector_tile$' --output-on-failure` after building the `vector_tile_tests` target.
