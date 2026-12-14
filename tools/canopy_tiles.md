# Coastal and urban canopy pages

The optional `data/canopy-height.bin` adds 30 pages on the Nā Pali coast of Kauaʻi and 12 around Hill Inlet on Whitsunday Island. Its 243 urban pages cover the London, Paris, Tokyo, Milan and Southend starters and the smaller Headingley, Bath, Florence, Somerville and Hachioji neighbourhoods. It shares the existing vector tree buffer and placement limits. Missing or damaged packs fall back to the ordinary map polygons.

## Rebuild

```sh
uv run tools/canopy_tiles.py
uv run tools/canopy_tiles.py --verify
uv run tools/canopy_tiles.py --offline
```

The first command reads only the needed canopy bands and land cover blocks into `.build/landcover`. Verification reads the archive alone. An offline rebuild requires both sets of cached sources.

A zoom 14 vector page corresponds to one pooled 1024 × 1024 canopy block. Local height maxima receive a stable rank to break plateaus. Where a low coastal forest is present in land cover but difficult to resolve in the height model, nearby heights guide the size of short trees and scrub. Additional small clumps fill only unused slots. The coastal pages contain 692,748 estimated crown groups.

The 1,889,641 urban groups use measured heights. A coarse land-cover pixel can span a street and the houses and trees along it. In built areas the bake requires at least five metres of height and six supporting samples of three metres or more in a five-by-five window. A finer peak detector retains small gardens, followed by a second pass at least three cells away from the first peaks. Both passes require canopy observations. Peak locations, individual stems, outlines and branch geometry are approximate. This survey predates many of the current map outlines.

For an individual compact example, run `uv run tools/city_starter.py headingley` and then `uv run tools/city_starter.py headingley --verify`. Substitute any of the five neighbourhood names in lowercase.

Land cover supplies a 256 × 256 woodland mask per page. This activates the forest floor on unclassified terrain. Explicit lawns, paths, pavement, roofs and water keep their existing exclusions. Measured groups replace woodland, garden and schoolyard guesses on residential and campus land. Parks, explicit garden polygons, orchards and other specific plantings retain their original positions. The street tree census, Central Park and the regional chart surveys have independent sources. The loader treats a surveyed page containing no trees as an observed gap.

## Format

All words use little-endian order. The 16-byte header holds `FCH1`, a page count, a peak count and the CRC-32 of the remaining bytes. Each eight-byte directory entry holds the Web Mercator page key `(y << 14) | x` and the exclusive end index in the record array. Entries increase by key. The directory is followed by one 8192-byte woodland mask per page, north to south, low bit first. The remaining words describe peaks ordered by source cell within a page. Bits 0–9 and 10–19 hold the column and row. Bits 20–27 hold height in quarters of a metre. Bits 28–30 hold an estimate of crown spread from nearby cover. The top bit is reserved.

## Data credits

- Meta and World Resources Institute, 2024. [High Resolution Canopy Height Maps](https://registry.opendata.aws/dataforgood-fb-forests/), accessed 14 December 2026. Source imagery for CHM © 2016 Maxar. [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Height estimates pooled, filtered and converted to crown groups.
- © ESA WorldCover project 2021 / Contains modified Copernicus Sentinel data (2021) processed by ESA WorldCover consortium. [ESA WorldCover 10 m 2021 v200](https://doi.org/10.5281/zenodo.7254221), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Resampled land cover used to infer low growth and forest floor coverage.
