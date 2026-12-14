# Ocean, estuaries and lakes

Wind from the [weather profile](weather.md) drives the water. The selected time fixes the wave phase and the distribution of residual foam. `--weather clear` gives a light breeze. `--no-waves` disables the spectral simulation and vertex displacement while retaining a cheaper analytic swell and small surface ripples.

## Measured water colour

Use `uv run tools/ocean_colour.py` from the checkout root to make `data/ocean.bc7.bin`. The optional BC7 array uses 21.3 MiB including mip levels. Both the distant globe and the near surface use the same [optical model](../shaders/ocean_colour.glsl). Machines without BC7 and installations without the atlas retain the procedural water model.

The data comes from the [Ocean Colour Climate Change Initiative dataset, Version 6.0, European Space Agency](https://climate.esa.int/en/projects/ocean-colour/), via the [Plymouth Marine Laboratory service](https://www.oceancolour.org/thredds/catalog-cci.html). The [source checksums](ocean_colour.sha256) pin twenty OPeNDAP responses. The [bake](ocean_colour.py) combines 2024 annual remote sensing reflectance at 443, 490, 560 and 665 nm into broad display bands. Only valid water samples contribute. A pyramid fills small gaps and defaults to a neutral spectrum far from observations. The [planet relief grid](planet.md) supplies mean offshore depth.

Four lower-resolution comparisons with the annual mean capture seasonal variation. A dated camera blends between January, April, July and October. Polar night and invalid samples revert to the annual mean. These are historical observations used as a seasonal cycle. Even a live weather session does not download current water quality. The colour conversion, roughness, wave breaking, suspended sediment and shallow bottom type are visual estimates.

`uv run tools/ocean_colour.py --verify` decodes both layers and checks a deep Pacific sounding, the blue-green ratio off Kauaʻi and the sediment-rich Thames estuary. `uv run --offline tools/ocean_colour.py --offline` repeats the bake from the local cache. The [coastal survey](coastal_relief.md) adds measured depth for the Nā Pali flight. For the other example shallows, install `exuma` and `whitsunday` with [city_starter.py](city_starter.py) and search for Exuma or Hill Inlet.

## From wind to a moving surface

The [ocean pass](../src/gpu_ocean.cpp) runs four two-dimensional, 256 × 256 inverse FFTs on the GPU. The [spectrum](../shaders/spectrum.comp) assigns reproducible phases and evolves them with deep-water dispersion. Three [periods](../shaders/sea_grid.glsl) divide a zoom 13 Mercator tile into 8, 65 and 523 repeats. Near San Francisco they span about 480 m, 59 m and 7.4 m. The fourth series crosses the grid obliquely, with basis vectors (3, −2) and (2, 3). It shares long-wave energy with the first band and breaks up visible repetition. Integer basis coefficients keep the phase continuous at camera tile boundaries.

The directional distribution follows the frequency-dependent [Mitsuyasu spreading model](https://pmc.ncbi.nlm.nih.gov/articles/PMC3721201/), with values of peak concentration chosen for a mixture of [wind waves and swell](https://energy.hawaii.gov/wp-content/uploads/2011/10/Wave-Energy-Resource-and-Economic-Assessment-for-the-State-of-Hawaii.pdf#page=129). The simulation fixes the dispersion clock to a reference latitude to avoid abrupt changes in phase during flight. Its spectral part repeats after 1,024 seconds. The other motions run on separate clocks.

The [surface pass](../shaders/ocean.comp) differentiates the displaced waves. Horizontal compression indicates where a crest breaks. An exponentially weighted history of compression is evaluated in frequency space, so foam can linger even in a recording started at an arbitrary second. The [terrain mesh](../shaders/terrain.vert) carries three displacement bands near the camera. The [water shader](../shaders/planet_water.glsl) resolves the fourth band in the surface normal. It transfers unresolved slope variance to the sky reflection and sun glitter. Windblown spray follows compressed crests on [two density grids](../shaders/spray.vert), with ballistic rise and a wind-stretched plume. These effects are visual approximations.

## What changes near land

- [Vector water masks](../shaders/atlas.glsl) identify a sheltered reach by sampling water and nearby banks across tile boundaries. The [Bay](../shaders/sea.glsl) attenuates incoming swell east of the headlands. Short waves survive and intersect in sheltered channels.
- The [river charts](../src/rivers.hpp) supply approximate water level and suspended sediment. A continuous field in Earth coordinates varies the colour within each reach, independent of seams between aerial photographs.
- A disturbed ray samples the skyline in the existing planar reflection target. In the Alps, low reflected rays sample the mountain elevation grid and filtered [orthophoto](alps.md). Unresolved wave slopes broaden the reflected [clouds](../shaders/water_sky.glsl) and spread the solar highlight along and across the wind.
- The [San Francisco coastal surveys](bay_coast.md) supply effective depths for breaking waves, the local swell shadow and the outlines of Seal Rocks. At Ocean Beach the fine foam and reflected sky follow the moving boundary between water and wet sand.
- Elsewhere the waterline follows terrain, vector masks and the local chart datum. Tides and sediment transport are omitted. Ferries and other [watercraft](watercraft.md) follow their own routes and motion cues.

## Reproducible views

Run these at the repository root. Add `--still .build/water.png --size 1280x800 --clean --validation` to capture one frame. The examples use the shipped offline data.

| View | Command | Check |
| --- | --- | --- |
| Hudson | `./run.sh --offline --ground 40.71635 -74.02765 3.5 104 4 --fov 36 --hour 15.1 --weather overcast --time 17.41` | Broken grey skyline reflections, visible dark troughs and short crossing waves |
| Golden Gate | `./run.sh --offline --at 37.8302 -122.4833 240 145 -9 --fov 37 --hour 13.5 --weather fair --time 9` | Bridge shadow, wind patches and the change in colour across the strait |
| Lake Thun | `./run.sh --offline --ground 46.690 7.720 5 265 -5 --fov 45 --hour 9 --weather clear --time 6` | Darker water under the mountains with a broken sky reflection |
| Pacific | `./run.sh --offline --at 36.802 -122.183 41.5 295.746 -4.908 --fov 43 --hour 18.8 --weather clear --time 11` | Low solar track in clear weather. Repeat with `--weather overcast` to check cloud attenuation |
| Pacific storm | `./run.sh --offline --ground 36.802 -122.183 18.5 201 -14 --fov 47 --hour 13.5 --weather storm --time 23.1` | Broken foam at the crests and fading patches in their wake |

Useful photographic comparisons include [Lower Manhattan from Jersey City](https://commons.wikimedia.org/wiki/File:Lower_Manhattan_Seen_from_Jersey_City.jpg), [Tower Bridge from above](https://commons.wikimedia.org/wiki/File:Tower_Bridge_%28aerial_view%29.jpg), [the Golden Gate from a boat](https://commons.wikimedia.org/wiki/File:Golden_Gate_bridge_from_boat.jpg), [sunset on the Bay](https://commons.wikimedia.org/wiki/File:Glorious_Sunset_over_the_Golden_Gate_Bridge_with_Alcatraz_Island_in_Shadow.jpg) and [rough open water](https://commons.wikimedia.org/wiki/File:Wea00816.jpg).
