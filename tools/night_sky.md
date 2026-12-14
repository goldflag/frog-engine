# Night flying

Try this near-full Moon above San Francisco. The location is in degrees, the height is metres above mean sea level and the last two angles are heading and pitch.

```sh
./run.sh --offline --at 37.819 -122.484 114 77 13 --fov 35 --utc 2025-11-06T03:15:00Z --weather clear
```

`--utc` fixes the astronomical instant. `--date` selects the model at 12 UT on that day and `--hour` rotates the sky to a local solar hour. The scene clock moves the weather and traffic separately. Use UTC for a photographic comparison. The [weather guide](weather.md) describes these controls.

## Optional data

```sh
uv run tools/night_sky.py
uv run tools/night_radiance.py
uv run tools/light_starter.py
uv run tools/night_sky.py --verify
uv run tools/night_radiance.py --verify
uv run tools/light_starter.py --verify
```

The [sky baker](night_sky.py) and [night lights baker](night_radiance.py) accept `--offline` after the first download. The [starter pages](light_starter.py) are ordinary vector pages. A viewer with downloads enabled can fill in other places while flying.

### Moonlight and stars

The [lunar ephemeris](../src/moon.cpp) evaluates a truncated periodic solution for the Moon’s position and range. The pole and prime meridian follow the IAU lunar orientation model. The engine subtracts the observer position in double precision before computing the viewing direction, phase and angular size. This matters most near the horizon. After twilight the Moon can drive directional shadows, cloud lighting and reflections. Night exposure compresses the brightness range. These are visual approximations.

The [sky shader](../shaders/night_sky.glsl) projects bright stars at the angular resolution of the camera. Urban skyglow, moonlight, daylight and clouds can obscure them. `data/sky.rgba.bin` is 1024 × 1024 RGBA8, about 4 MiB. The top half holds diffuse starlight in RGB and lunar reflectance in alpha. The lower half holds six 256 × 256 faces, including two cells of overlap. Each occupied cell encodes a point’s two-dimensional offset, intensity and colour. The baker resolves about 9,000 sources and keeps the strongest in each occupied cell.

The `ephemeris` test covers lunar orientation, phase and observer displacement. The atlas verifier checks Sirius, Vega and Polaris and the lunar image contrast. A separate check against [NASA’s 2025 hourly table](https://svs.gsfc.nasa.gov/5415/) compared all 8,760 geocentric directions in J2000. The median angular difference was 0.004° and the largest was 0.019°. This does not measure atmospheric refraction or accuracy outside the test year. Pose exports include the geometric Moon direction in Earth-centred coordinates, apparent angular diameter in degrees and illuminated fraction.

### Lights on the ground

The [planet map](planet.md) supplies a continuous global backdrop. The optional `data/night-radiance.bin` adds the 2025 annual mean at 15 arc seconds, roughly 460 m north to south. Coverage extends from 65° S to 75° N. The file stores independently compressed two-degree windows. Up to 16 windows are resident at a time. Sixteen pixels of overlap surround the 480 × 480 samples in each window so filtering remains continuous.

Closer to the ground, the [night raster](../src/night_raster.cpp) uses road classes, land use, vegetation and water from [OpenFreeMap](vector_tiles.md). These masks concentrate light along streets and around developed areas. The engine draws a subsample of lamps in 3D at flight altitudes. The [street scene](street_life.md) supplies close geometry. Light colours, individual lamp positions and lit rooms are inferred. Annual means cannot identify current outages, traffic or individual establishments.

## Credits and references

- NASA’s Scientific Visualization Studio, Ernie Wright. [Deep Star Maps 2020](https://svs.gsfc.nasa.gov/4851/), derived from Gaia, Tycho and Hipparcos observations. The engine separates the bright points and filters the background.
- NASA’s Scientific Visualization Studio, Ernie Wright. [CGI Moon Kit](https://svs.gsfc.nasa.gov/4720/), LRO, NASA Goddard Space Flight Center and Arizona State University. We resample the lunar colour map to grayscale. [SVS usage information](https://svs.gsfc.nasa.gov/help/).
- Jean Meeus, *Astronomical Algorithms*, second edition, chapter 47. [JPL NAIF planetary constants kernel 00011](https://naif.jpl.nasa.gov/pub/naif/generic_kernels/pck/pck00011.tpc) supplies the lunar pole and meridian model.
- This product was made utilizing VIIRS Nighttime Lights (VNL V2.2) data produced by the Earth Observation Group, Payne Institute for Public Policy, Colorado School of Mines. [EOG product](https://eogdata.mines.edu/products/vnl/), [annual composite method](https://doi.org/10.3390/rs13050922), [licence](https://eogdata.mines.edu/files/EOG_products_CC_License.pdf), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). We read the [masked 2025 average](https://data-geo.baobabtech.app/vnl/v22/2025/average_masked.tif) from an independent mirror, check the source digest, encode the radiance logarithmically and split it into pages.
