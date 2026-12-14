# Distant city silhouettes

The [skyline decoder](../src/distant.cpp) reads uncompressed zoom 13 OpenMapTiles pages. It uses the same [checked MVT reader](../src/vector_wire.hpp), XYZ convention, geographic tile centre and local east/south axes as the [detailed city layer](vector_tiles.md). Both levels use the [same source and attribution](vector_tiles.md#source-and-attribution). The renderer supplies terrain elevation.

## From outlines to blocks

The zoom 13 building layer can group hundreds of exteriors into one multipolygon. In the starter data, that geometry merges adjacent roofs and omits heights. Some Tokyo exteriors span several streets. A single bounding box would also cover much of the open space inside those outlines.

1. Rasterize mapped water, land cover, selected recreation and transport areas, major streets, minor roads, rail lines, rivers and canals onto a north-up 512 × 512 exclusion mask. The reader processes buildings last so layer order has no effect. Small service lanes and footpaths can run under a block.
2. Estimate a street grid from each exterior's edge directions. The angle vote uses four times the edge angle, weighted by squared edge length. Opposite sides and right angles then agree. Scan the rings in that local frame, pairing crossings to preserve courtyard openings.
3. Split each scanline at the tile boundary and at masked samples. Merge neighbouring rows where their occupied intervals overlap by at least two thirds of the wider interval. Keep the common part of the intervals. Discard strips narrower than two samples on either axis or smaller than 120 square metres.
4. Divide long strips into pieces up to 88 × 76 metres and inset each side by 2 percent. The largest 2,048 pieces survive on dense pages. A seed derived from the world position breaks ties between equally sized pieces so a regular street grid keeps representatives throughout the page.

Each [32-byte block](../src/distant.hpp) gives the centre, orientation, half-extents, height and a numeric 24-bit sRGB colour. Coordinates use the local inverse Mercator scale at the tile centre with a third-order correction along the north-south axis.

## Visual estimates

Roofline estimates use nearby covered area before trimming the page. The decoder averages up to nine neighbouring cells of a 16 × 16 grid. The world seed varies the storey count and facade colour. The palettes follow the material families in the [detailed decoder](../src/vector_buildings.cpp). A small set of downtown areas in New York, Chicago, London and Tokyo receive an additional height allowance that decreases with distance from each centre. Central Paris uses a narrower range of heights.

These blocks depict distant built-up areas. Their dimensions, heights and colours are visual estimates. The source generalizes streets and individual roofs. Raster sampling can leave short overlaps at boundaries, miss narrow courtyards or split one building at a tile seam. The geometry is unsuitable for measuring buildings or identifying individual structures.

## Bounds and tests

Both vector levels limit uncompressed input to 8 MiB, 128 layers and 800,000 source vertices. The skyline decoder bounds raster work, polygon crossings and provisional blocks. Malformed data and excessive work raise `std::runtime_error`. An empty page returns the projected tile with no blocks.

The [standalone test](../tests/distant_tests.cpp) constructs wire fixtures in memory. It covers projection, orientation, separate rings and courtyards, masks, layer ordering, deterministic dense-page selection and malformed input. From the repository root, run the following commands.

```sh
mkdir -p .build/distant
clang++ -std=c++20 -Isrc tests/distant_tests.cpp src/distant.cpp -o .build/distant/tests
.build/distant/tests
```
