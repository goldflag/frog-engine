# Tropical shallows

Search for **Hill Inlet** on Whitsunday Island in Queensland or **Exuma** in The Bahamas. Look along the coast to see the change from deep blue channels to pale sand. The extent of the dry strand comes from several 2025 observations. It represents a composite waterline. There is no tide prediction.

## Install or rebuild

```sh
uv run tools/city_starter.py whitsunday
uv run tools/city_starter.py exuma
uv run tools/ocean_colour.py
uv run tools/shallow_banks.py
uv run tools/shallow_banks.py --verify
```

The [coastal woodland pack](canopy_tiles.md) supplies the forest at Hill Inlet. The [global ocean](ocean.md) alone can distinguish the dark channels in light carbonate banks using the normal satellite pages. `data/shallow-banks.bin` adds an estimated optical path, a higher resolution waterline and local surface colours. The file uses about 47 MiB. Use `uv run --offline tools/shallow_banks.py --offline` once the inputs are cached in `.build/shallows`.

## Method

The [baker](shallow_banks.py) uses cloud-free portions of six Sentinel-2 passes at Hill Inlet and three at Exuma. At Hill Inlet, the clearest three passes showed unusually exposed bars. Where at least two other passes show a blue excess and little near infrared light, we use their median to estimate the flooded bank. Where the dry and flooded areas overlap, we estimate the shape of each sandbar from how much red light still emerges on those wetter days. A common dark-water reference reduces glint and differences between observations. The near infrared signal helps separate dry beach from bright underwater sand. We blend a local beach profile into the 30 m elevation model and limit the effect of the canopy along the shore. The green signal varies with the light path through the water. The red signal adds detail in the shallows. The model uses different attenuation coefficients in the two regions.

These are **optical estimates**. Bottom reflectance, suspended sediment, sun angle and tide can all affect the derived path. Negative values approximate the light path in metres. They have no navigational or surveying use. The engine distinguishes optical pages from the NOAA survey. It applies gentler waves over the shallows and re-evaluates the visible bottom under changing light. With both packs installed, survey soundings take precedence where available.

The FCB3 file uses the [FCB2 directory and planes](coastal_relief.md). Only negative elevations change. In the first eight metres underwater the code decreases from 2048 to 1024 at 128 codes per metre. Below that it decreases at 16 codes per metre. The finer spacing avoids visible contours across pale sand. It does not describe the measurement accuracy. Heights on land and the original survey format keep six codes per metre. Earlier shallow packs still load, with their original depth precision.

The two references for Queensland show the [inlet from the lookout](https://commons.wikimedia.org/wiki/File:Hill_Inlet_at_the_end_of_Whitehaven_Beach_in_the_Whitsundays.JPG) and [the beach at high tide](https://commons.wikimedia.org/wiki/File:Hill_Inlet_and_Whitehaven_Beach.jpg). The [Exuma aerial view](https://commons.wikimedia.org/wiki/File:Depths,_shallows_and_clouds._Exuma_(38154807424).jpg) and [submerged ridges](https://commons.wikimedia.org/wiki/File:Subaqueous_carbonate_sand_ridges_(Exuma_Islands,_Bahamas)_1.jpg) show how the sand and channels remain visible at altitude. The photographs are references only.

`--verify` checks file layout, every page checksum and seven reference points including the Hill Inlet lookout, exposed sand, a submerged bar and an offshore channel. The `tile_io` and `tiles` tests exercise the general decoder, optical and survey page distinction, independent coverage and signed elevations.

## Data credits

Contains modified Copernicus Sentinel data 2025. [Sentinel-2 L2A](https://registry.opendata.aws/sentinel-2-l2a-cogs/) bands B02, B03, B04 and B08 from 55KGT on 13 June, 3 July, 17 and 29 August, 21 September, 8 October and 18QUM on 28 April, 28 May and 29 December. Source windows and elevation tiles use [pinned checksums](shallow_banks.sha256).

[Copernicus GLO-30](https://registry.opendata.aws/copernicus-dem/) from the public global 30 m distribution, cropped and resampled. The [Copernicus terms](https://dataspace.copernicus.eu/explore-data/data-collections/copernicus-contributing-missions/collections-description/COP-DEM) specify this notice for the modified data.

> produced using Copernicus WorldDEM-30 © DLR e.V. 2010-2014 and © Airbus Defence and Space GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.
