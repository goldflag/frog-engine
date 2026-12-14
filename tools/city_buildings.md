# San Francisco Bay buildings

`data/bay.buildings.bin` contains 211,025 building volumes on a 24,576 m square centered at 37.793° N, 122.433° W. The map extends beyond the rendered district so that terrain blending can use the outer margin. A building with setbacks can contribute several volumes. The renderer substitutes custom geometry for selected volumes, including [the eight Steiner Street buildings and the park station](alamo.md), and draws the major bridges separately. After removing those volumes and clipping the perimeter, the reference chart draws from 184,255 volumes. An optional [residential layer](alamo.md#citywide-housing-data) contributes construction era, material and storey hints. A visible volume may represent part of one building.

## Data and attribution

© OpenStreetMap contributors, Overture Maps Foundation. This derivative building database is available under the [Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/). The source is [Overture Maps Buildings](https://docs.overturemaps.org/guides/buildings/), release 2026-11-18.0, using the [building](https://stac.overturemaps.org/2026-11-18.0/buildings/building/collection.json) and [building part](https://stac.overturemaps.org/2026-11-18.0/buildings/building_part/collection.json) collections.

The regional source records credit [OpenStreetMap contributors](https://www.openstreetmap.org/copyright), [Esri Community Maps contributors](https://communitymaps.arcgis.com/home/) ([CC BY 4.0](https://creativecommons.org/licenses/by/4.0/)), Microsoft's [Global ML Building Footprints](https://github.com/microsoft/GlobalMLBuildingFootprints) and [USGS 3D Elevation Program](https://www.usgs.gov/3d-elevation-program) lidar. See [Overture's attribution guide](https://docs.overturemaps.org/attribution/#buildings). Frog projects, selects, simplifies and triangulates the footprints, resolves duplicate volumes, and estimates missing attributes.

## Rebuild

From the repository root, use `uv run tools/city_buildings.py`. The script needs curl and Python 3.12 or newer. The first run reads about 73 MiB via HTTPS byte ranges. File names and row groups were selected from the STAC bounding boxes and GeoParquet column statistics. SHA-256 digests pin the footers and compressed row groups. Keep the `.footer` and `.rg` files in `.build/city-footprints/` to rebuild after the upstream release expires.

- `uv run tools/city_buildings.py --offline` rebuilds from those ranges. Add `--offline` immediately after `uv run` to require cached Python packages too.
- `uv run tools/city_buildings.py --verify` checks the baked file, including identities, offsets, vertex bounds, winding, local triangle indices and roof areas.
- Add `--check-order` to a bake to rebuild a second time with all input records in reverse order and compare the bytes before publishing.
- The reference file has 1,642,192 points and 3,660,426 indices. Its SHA-256 is `c6913ced3fa333f027df69a3193bbfc2313e3fb1d4c897e50770c9ca4fbcb1df`.

## Geometry and interpretation

A full set of mapped parts can replace the outer building if its area covers at least 96.5% of the parent and its tallest usable part reaches at least 90% of the reported height. The compiler retains a single parent outline for Salesforce Tower, Transamerica Pyramid, Coit Tower, the Ferry Building, Sutro Tower and the Palace of Fine Arts. It skips underground structures, mapped bridge assemblies, selected open structures and very small outlines. Shared walls on adjoining small lots are simplified together. Towers preserve finer detail. The file stores only exteriors, so courtyards can fill in. A tower and its lower podium can overlap. Residual slivers or misplaced structures in the source map can still appear.

The source supplies heights for 188,056 volumes. These can include rounded values, remote estimates or contributor observations. Of the 22,969 missing heights, 1,025 use reported floor counts. The remainder use footprint size, likely use and a stable identity. Building classes are largely inferred. Only 416 volumes have explicit pitched or flat roof hints, and only 186 carry nonzero facade colors. Other materials, windows, roofs and lights are procedural.

## FB03 layout

Numbers are little-endian. The 16-byte header holds four ASCII magic bytes `FB03`, then unsigned 32-bit counts of records, points and triangle indices. Four contiguous sections follow this convention.

1. Header.
2. Each 40-byte record uses Python struct format `<QIIIIffII`. Fields in order are a 64-bit ID, first point, point count, first index, index count, top height, minimum height, flags and a color in `0x00RRGGBB` sRGB. Zero color requests a generated facade. Heights are metres above the local ground datum.
3. Each point is two 32-bit floats in metres east and south. The equirectangular projection uses a spherical radius of 6,371,000 m and the center latitude as the standard parallel. Positive signed area in x,z selects the winding. The last point connects back to the first.
4. Each triangle contains three unsigned 32-bit indices relative to the first point of its own record. The winding matches the footprint.

Records sort by 256 m cell and stable ID. The ID is the little-endian 8-byte BLAKE2b digest of the ASCII Overture feature ID using personalization `FrogBay1`. Multipolygon components after the first append `/1`, `/2` and so on. Worker order, camera position, and level of detail have no effect on it. A different source release may change identifiers or components.

| Bit | Meaning when set |
| --- | --- |
| 0 | Top height estimated during the bake |
| 1 | Residential |
| 2 | Commercial |
| 3 | Industrial |
| 4 | Pitched roof hint |
| 5 | Individual building part |
| 6 | Source subtype missing |
| 7 | Estimated height uses a floor count |
| 8 | Flat roof hint |
| 9 | Unsupported base lowered to the next support |
