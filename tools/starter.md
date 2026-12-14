# Offline flights

The optional starter set fills the gap between the [global map](planet.md) and the [Alpine chart](alps.md) during the descent in view **6**. It follows view **7** across the Swiss border into Italy. A separate group around Mount Fuji supports view **9** through the same streaming system, with no special terrain layer.

## Prepare the tiles

Run `uv run tools/starter.py` from the checkout root with curl and [uv](https://docs.astral.sh/uv/) installed. The complete bake uses 445 pairs in 890 image requests with at most two in flight. The set occupies about 49.6 MiB. Each response has a 512 KiB cap. The script stores a pair only after both images decode at 256 × 256. Rerun after an interruption to reuse verified pairs.

Run `uv run tools/starter.py --verify` to check every expected file, tile address, checksum and image without fetching tiles. The checks sample terrain at Simplon Pass, Lake Maggiore, Lake Como, Milan and Mount Fuji, plus imagery over both lakes to catch mismatched coordinates. Use `uv run --offline tools/starter.py --verify` to keep uv itself offline after its first setup.

The renderer opens `data/starter/{z}/{x}/{y}.frog` as a read-only source. Each file contains one FG01 record with the original JPEG and PNG payloads. The address is Web Mercator XYZ, with y increasing southward. The writable cache takes precedence over starter files. The generated directory stays outside version control.

## Coverage

The European set combines a six-by-six square at levels 6 through 10 with a corridor from 46.31° N, 8.33° E to 45.30° N, 9.38° E. It extends beyond the final camera and leaves extra room around the lakes. The Japan set centres on 35.361° N, 138.727° E.

| Zoom | Switzerland and Italy | Mount Fuji | Total |
|---|---:|---:|---:|
| 6 | 36 | 9 | 45 |
| 7 | 36 | 9 | 45 |
| 8 | 36 | 9 | 45 |
| 9 | 41 | 9 | 50 |
| 10 | 56 | 9 | 65 |
| 11 | 65 | 9 | 74 |
| 12 | 71 | 25 | 96 |
| 13 | 0 | 25 | 25 |

The selection prioritises the camera routes. Neighbouring views may use a coarser level. The viewer can stay offline everywhere with the resident map and any previously cached detail.

## Sources

Each pair uses [EOxCloudless 2016 imagery](alps.md#source-credits) and [Terrain Tiles in Terrarium format](tiles.md). Keep the source credits with the application and exported views.
