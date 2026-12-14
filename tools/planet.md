# Global Earth maps

Run `uv run tools/planet.py` from the repository root with [uv](https://docs.astral.sh/uv/) and curl installed. The baker retrieves 12 source files (about 58 MiB), checks their SHA-256 digests and caches them in `.build/planet-base/`. A failed download or verification leaves the previous maps in place. Rerun to resume. The completed maps occupy 152 MiB and work offline.

- `uv run tools/planet.py --verify` checks the finished rasters without needing the source files. It tests elevations on three continents and Antarctica, city lights, desert and ocean colours, polar continuity and cloud density.
- `uv run --offline tools/planet.py --offline` rebuilds without network access once both the Python packages and source files are cached. For a source checksum mismatch, confirm the upstream version before changing a digest.

## Raster layout

All files are headerless, row-major equirectangular maps with north at the top. Coordinates in degrees map to normalised UV as `u = (longitude + 180) / 360` and `v = (90 - latitude) / 180`. Each cell stores the value at its centre. Repeat U and clamp V when sampling. The filter wraps across the dateline and the polar rows converge to a single value per pole.

| File | Dimensions | Format | Size |
|---|---:|---|---:|
| `data/planet.rgba.bin` | 8192 × 4096 | RGBA8, sRGB daytime colour and linear night-light mask in A | 128 MiB |
| `data/planet.h16.bin` | 4096 × 2048 | Unsigned little-endian 16-bit metres above sea level | 16 MiB |
| `data/planet.clouds.bin` | 4096 × 2048 | R8 normalised cloud density | 8 MiB |

Read RGB and alpha independently. Alpha zero means a dark night-time pixel, including unlit land. The two masks use relative intensities from 0 to 1 for shading. Terrain below sea level is clipped to zero. The angular spacing of an elevation cell corresponds to about 9.8 km at the equator, so summits and coastlines become more accurate as local terrain arrives. These maps represent different observation dates. They provide a static visual baseline and cannot establish current weather, ice conditions or present-day development.

## Sources and credits

- **Daytime imagery from NASA Earth Observatory.** Reto Stöckli's [Blue Marble Next Generation, July 2004 base map](https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/base-map/), made with MODIS data. We downsample the 21,600 × 10,800 JPEG without baked topographic shading. [NASA's source notes](https://science.nasa.gov/earth/earth-observatory/blue-marble-next-generation/) describe the uniform deep-ocean colour and cloud removal.
- **Night lights from NASA Earth Observatory.** [Black Marble 2016, 3 km grayscale](https://science.nasa.gov/earth/earth-observatory/earth-at-night/maps/), Suomi NPP VIIRS data, [Miguel Román and the NASA Goddard team](https://science.nasa.gov/svs/black-marble-2016/). We resample the image, remove faint JPEG noise and pack the result into alpha.
- **Sea ice from NOAA National Centers for Environmental Information.** [Daily OISST v2.1](https://www.ncei.noaa.gov/products/optimum-interpolation-sst), 15 July 2004, [Huang et al.](https://doi.org/10.1175/JCLI-D-20-0166.1). We interpolate the quarter-degree ice concentrations and use them to blend a pale ice colour into the daytime image.
- **Relief from Scripps Institution of Oceanography and GMT.** [SRTM15+ v2.7 via GMT Earth Relief](https://www.generic-mapping-tools.org/remote-datasets/earth-relief.html), [Tozer et al. (2019)](https://doi.org/10.1029/2019EA000658). We join the eight pixel-registered 3 arc-minute tiles, discard bathymetry, resample and round to whole metres.
- **Clouds from [Solar System Scope](https://atlas.solarsystemscope.com/textures/), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).** We convert the [8K Earth Clouds map](https://atlas.solarsystemscope.com/textures/download/8k_earth_clouds.jpg) based on NASA imagery to grayscale, filter it down to 4096 × 2048 and smooth its polar rows.

Include these credits and the cloud map licence when sharing the derived assets. Keep NASA Earth Observatory and Solar System Scope in the imagery credits.
