# Alpine terrain

The regional chart adds a square of the Bernese Alps to the [global map](planet.md). It covers about 47.126° N to 45.974° N and 7.163° E to 8.837° E, including the Eiger, Jungfrau and Aletsch Glacier. The two files below are optional and improve the detail on views 1 through 7.

## Prepare or check the data

From the repository root, run `uv run tools/alps.py`. This needs curl and [uv](https://docs.astral.sh/uv/). With an existing Python 3.11+ environment containing NumPy and Pillow, `python3 tools/alps.py` also works.

The first run downloads six GeoTIFFs and 1,560 JPEG tiles, about 270 MiB in all. Imagery requests are limited to two at a time. Keep `.build/alps/` to make subsequent runs local. Rerun after an interruption to resume. A fresh build can take several minutes, depending on the public servers.

| Command | Purpose |
|---|---|
| `uv run tools/alps.py --verify` | Verify existing binary sizes, alpha coverage, four landmarks and a glacier location. No terrain source files needed. |
| `uv run tools/alps.py --offline` | Regenerate both maps from the cache and fail if a source tile is missing. |
| `uv run tools/alps.py --seed /path/to/s2cloudless-2016` | Seed missing imagery from an optional read-only cache laid out as `13/x/y.jpg`. Use only the 2016 Web Mercator layer. |

The flags control terrain downloads. uv may still need to install Python dependencies on its first invocation. Keep the cached sources and generated files out of version control.

The optional [regional SWISSIMAGE blend](swiss.md#match-the-regional-map) adds Swiss orthophotography to the colour map and keeps this terrain. With the blend installed, include the additional SWISSIMAGE © Federal Office of Topography swisstopo credit when distributing views.

## Raster contract

Both headerless files have 4,096 rows of 4,096 texels each. Rows run north to south and columns west to east. A texel spans 31.25 m.

| File | Encoding | Bytes |
|---|---|---:|
| `data/alps.h16.bin` | Little-endian unsigned 16-bit metres above sea level, no offset | 33,554,432 |
| `data/alps.rgba.bin` | 8-bit sRGB red, green, blue and opaque alpha | 67,108,864 |

At local coordinates (x, z) in metres, the texture coordinates are `(0.5 + x/128000, 0.5 + z/128000)`. The centre is 46.55° N, 8° E. x increases east, z increases south. The bake uses the equirectangular projection with radius 6,371,000 m and longitude scale fixed at the centre latitude. Texel (i, j) has its centre at `((i - 2047.5) × 31.25, (j - 2047.5) × 31.25)`.

The converter honours the DEM's point samples, filters the joined elevation grid bicubically and rounds to metres. It resamples the complete imagery mosaic with a Lanczos filter, recalculating the Mercator projection every 32 rows. The photograph contains baked shadows and some clipped snow. Measured surface height can differ from bare terrain and survey marks.

## Check the view

The first two routes start near the following points. Headings increase clockwise from north.

| View | Eye (x, y, z) in metres | Heading | Pitch |
|---|---|---:|---:|
| Eiger north face | (−1,450, 3,550, −11,000) | 167° | −4° |
| Aletsch Glacier toward Konkordiaplatz | (5,735, 4,250, 10,950) | 340° | −15° |

At the centre the DEM reads 3,543 m. The first bake placed Lake Thun at 558 m, Lake Brienz at 566 m and the Eiger sample at 3,954 m. Use these grid values for registration checks. Surveyed heights may differ.

## Source credits

**Elevation.** [Copernicus GLO-30](https://registry.opendata.aws/copernicus-dem/) from the public global 30 m distribution, cropped and resampled. The [Copernicus terms](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) specify this notice for the modified data.

> produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.

**Imagery.** [EOxCloudless 2016](https://cloudless.eox.at/license-non-commercial), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The script mosaics, crops and reprojects the 2016 layer. Keep the [visible imagery credit](https://cloudless.eox.at/documentation/faq) with views and exports.

> EOxCloudless https://cloudless.eox.at by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016 & 2017)
