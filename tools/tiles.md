# Streaming terrain tiles

The globe has a resident base map. Global tiles add colour and relief together. Regional photos and elevation tiles load independently. The local cache is checked first, then any read-only tiles in `data/starter`, then HTTPS if the viewer is online. Offline mode issues no network requests and makes no changes to either store. A missing or rejected tile leaves the coarser layer visible.

## Scheduling and limits

[TileSet](../src/tiles.cpp) updates the view every 100 ms in flight and immediately on a jump. Where surveys are available, the viewer starts with the projected centre of the view and the ground under the camera. It interleaves those requests with up to 112 global colour and elevation pairs, ordered coarse to fine beneath the camera. Other requests fill the view cone and nearby ground. Inside the Alps and Bay charts, fully covered cells skip global requests but can receive regional surveys. Each level uses a sliding 7 × 7 window inside an 8 × 8 page table. The 640 entries for ten levels take 10 KiB per frame.

The CPU and GPU each keep at most 160 decoded global pairs (60 MiB), 72 photos (18 MiB) and 56 elevation pages (28 MiB). Up to three tiles upload in a frame. Pages fade in over 0.4 seconds and blend toward the next available parent along missing edges. The same page weights apply to camera height queries, vertex displacement and patch culling. The viewer can still load an older cache ending at zoom 13 and fill the two finer levels as they become available.

[TileIO](../src/tile_io.hpp) accepts the current missing tiles in priority order. A new request replaces old work, including stale decoded tiles. Two workers service local reads and image decoding before starting new downloads. Each worker reuses HTTP connections and checks for cancellation during transfers. Apple and Linux builds use libcurl 7.66 or newer. Windows builds use WinHTTP.

- Each request keeps up to 512 distinct valid keys. At most 32 decoded or in-flight tiles occupy the queue. A decoded tile uses 256–512 KiB, so the queue holds at most 16 MiB of decoded pixels. Decoder scratch space, compressed HTTP bodies, resident tiles and GPU storage are separate.
- The writable cache defaults to 1 GiB of compressed tile files. A background worker inventories it on startup. Recent reads update file timestamps at most once a minute. Oldest files are evicted in batches. A zero budget disables new disk writes. The packaged tiles have their own read-only directory.
- A failed download backs off for 2 to 64 seconds per key. Repeated connection failures slow down requests across keys. HTTP 429 or 503 pauses new downloads for at least 30 seconds. Regional HTTP 404 responses and invalid survey payloads back off for ten minutes. Offline misses are retried after 30 seconds if still requested.
- `hits` counts successful disk or packaged reads, `downloads` counts successfully decoded network tiles, `bytes` measures compressed HTTP bodies, and `failures` counts corrupt local records or unsuccessful network tiles. A normal offline miss does not count as a failure.

## Regional surveys

Press **I** to see the finest aerial and elevation zooms loaded for the current view. A dash means that no matching tile has loaded for that layer. A single tile can set the maximum while its neighbours are still loading. Press **L** three times from normal rendering to see how imagery levels blend across the ground. Press it once more to return to normal.

When streaming is on, fly near the ground or zoom in to see finer surveys. The viewer requests the visible area from each provider over HTTPS. It uses the same disk cache, offline switch and network limits as the global layer. No regional download is needed to start. Use `--offline` to reuse cached surveys and `--no-stream` for the resident charts only.

| Area | Aerial imagery, 256 px | Elevation, 512 px |
|---|---|---|
| Switzerland | [SWISSIMAGE](https://docs.geo.admin.ch/visualize-data/xyz.html) from wmts.geo.admin.ch, z14–20 | Mapterhorn including swissALTI3D, z14–17 |
| Contiguous U.S. | [USDA NAIP via USGS](https://imagery.nationalmap.gov/arcgis/rest/services/USGSNAIPImagery/ImageServer), EPSG:3857 image exports, z14–19 | Mapterhorn including USGS 3DEP, z14–16 |
| Central New York City | [NYC 2024 orthophotos](https://www.arcgis.com/home/item.html?id=423f15185bd04f8dad8d99fba736772f) via tiles.arcgis.com, z17–20 over NAIP | z15–16 over the existing charts |
| Alaska and Hawaii | Existing imagery | Mapterhorn z13–16 where available, preserving the local Kauai cliff survey |

[Mapterhorn](https://mapterhorn.com/data-access/) serves lossless Terrarium WebP tiles at `https://tiles.mapterhorn.com/{z}/{x}/{y}.webp`. At latitude 47° the finest Swiss requests sample about 0.10 m per photo pixel and 0.41 m per elevation cell. At 40° the corresponding continental U.S. spacings are about 0.23 m and 0.91 m. These are request spacings. Actual survey dates, native resolution and coverage vary, and a finer zoom may simply resample the same data. U.S. coastal and island coverage can be partial. The viewer preserves the Bay shoreline, airport grading and detailed inset imagery in downtown San Francisco.

[Regional selection](../src/regional_tiles.cpp) uses camera clearance, field of view and screen footprint. The closest mesh ring also uses clearance to preserve detail high in the mountains. A 7 × 7 window per level fits a separate 8 × 8 page table. The view can request up to 68 photos and 52 elevation pages, leaving space for the transition as the camera moves. [Natural Earth](https://www.naturalearthdata.com/) 5.1.2 public-domain outlines approximate service coverage. Regenerate them with `uv run tools/regional_bounds.py`.

The files use the global header and checksum below. An `.aerial` record uses magic `FA01` with only the first payload, a JPEG or PNG up to 512 KiB. ArcGIS may append a compressed validity mask. A `.dem` record uses `FE01` with only the second payload, a WebP up to 1 MiB. The decoder rejects lossy, animated or incorrectly sized relief and stores above-water heights in eighths of a metre. Missing edges fade into their parents. Photo and elevation cache keys are distinct even at identical XYZ coordinates.

## Global coordinates and format

The key is Web Mercator XYZ with zoom 6–15, x increasing eastward and y increasing southward. Each square has 256 × 256 pixels. Source rows begin at the north edge. At zoom 15 the grid spacing is about `4.77 × cos(latitude)` metres. Actual survey resolution varies by region. A finer tile may contain resampled data from a coarser survey. Near the poles, beyond Web Mercator coverage, the viewer uses the resident globe.

| Layer | Request | Decoded data |
|---|---|---|
| EOxCloudless 2016 | `https://tiles.maps.eox.at/wmts/1.0.0/s2cloudless_3857/default/g/{z}/{y}/{x}.jpg` | Opaque sRGB RGBA8 |
| [Terrain Tiles on AWS](https://registry.opendata.aws/terrain-tiles/) | `https://elevation-tiles-prod.s3.amazonaws.com/terrarium/{z}/{x}/{y}.png` | [Terrarium](https://github.com/tilezen/joerd/blob/master/docs/formats.md#terrarium) converted to unsigned 16-bit values in sixths of a metre |

Terrarium height in metres is `256 × R + G + B / 256 − 32768`. The decoder clamps this to 0–9,500 m and rounds to the nearest sixth of a metre. The GPU multiplies normalized streamed height samples by `65535 / 6`. The resident globe and local charts keep their original whole-metre encoding. At levels 11–15, the decoder also repairs paired positive and negative spikes surrounded by nearly flat terrain. The original bytes stay intact in the cache. This handles two corrupt patches north of Mount Fuji while preserving isolated summits. Imagery dates, elevation surveys and coastlines can differ among the layers.

Each file is `{z}/{x}/{y}.frog` and has a 28-byte little-endian header. Its Python [encoder](starter.py) uses `struct.pack("<4s6I", b"FG01", z, x, y, jpeg_size, png_size, checksum)`. The payload is the original colour image followed by the Terrarium PNG. Over open water EOX may send indexed PNG data for a request ending in `.jpg`. The decoder accepts JPEG and PNG and expands the image to RGBA. The checksum is 32-bit FNV-1a over the payload, starting at 2166136261. Each source body is limited to 512 KiB. Both images must decode at the expected size before publication by atomic rename.

## Water

Where a vector ground tile is available, its water channel defines the shoreline and a coarser sample gives a narrow foam band. Elsewhere, the renderer estimates water from elevation, surface slope and colour. Shadows, reservoirs and sediment can confuse that estimate. San Francisco Bay retains its dedicated coastline and water material. Wind-driven swell and fine ripples use Earth-fixed coordinates. These surface effects leave the cached elevations and ground queries unchanged.

## Checks

```sh
cmake --build .build/release --target tiles_tests regional_tiles_tests stream_tests tile_io_tests
ctest --test-dir .build/release -R '^(tiles|regional_tiles|stream|tile_io)$' --output-on-failure
.build/release/tile_io_tests --live
```

The default tests cover tile selection, date-line wrapping, local chart coverage, parent fallback, streaming and eviction. Synthetic records include a fractional elevation and a below-sea-level sample. The tests exercise short and damaged records, mismatched keys, seed fallback, request replacement, local priority, backpressure and the disk budget. The optional live test requests one Alpine pair, repairs a corrupted file, reopens the cache offline and compares every decoded colour and height.

## Credits

SWISSIMAGE and swissALTI3D © swisstopo. Includes material © (2016–2018) Planet. All rights reserved. Follow the [Swiss federal service terms](https://www.geo.admin.ch/en/general-terms-of-use-fsdi) for interactive use. Use the official download products for bulk access.

USGS, USDA, The National Map, NAIP orthoimagery and USGS 3DEP. New York City imagery © City of New York, NYC Office of Technology and Innovation. See [Mapterhorn source credits and licences](https://mapterhorn.com/attribution/) for regional elevation datasets. The viewer resamples and relights the imagery and converts elevation to its terrain grid.

[EOxCloudless](https://cloudless.eox.at) by [EOX IT Services GmbH](https://eox.at) (Contains modified Copernicus Sentinel data 2016 & 2017). The [2016 layer](https://cloudless.eox.at/license-non-commercial) uses [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Retain the visible credit in screenshots and published views. The viewer resamples and relights the imagery.

Mapzen Terrain Tiles via the [AWS Open Data registry](https://registry.opendata.aws/terrain-tiles/), accessed on 2026-12-14. See the [source attribution list](https://github.com/tilezen/joerd/blob/master/docs/attribution.md) for provider notices.

| Coverage | Providers and credits |
|---|---|
| ArcticDEM | DigitalGlobe, Inc. imagery. National Science Foundation awards 1043681, 1559691 and 1542736 funded the elevation models. |
| Australia | © Commonwealth of Australia, Geoscience Australia, 2017 |
| Austria | Digitales Geländemodell (DGM) Österreich, © offene Daten Österreichs |
| Canada | Includes data under the Open Government Licence – Canada |
| Europe | EU-DEM layers from Copernicus data and information funded by the European Union |
| Global | NOAA ETOPO1. US Geological Survey GMTED2010 and SRTM. |
| Mexico | Continental relief, INEGI, 2016 |
| New Zealand | © Crown copyright 2011, Land Information New Zealand and the New Zealand Government. All rights reserved. |
| Norway | © Kartverket |
| United Kingdom | © Environment Agency copyright and/or database right 2015. All rights reserved. |
| United States | US Geological Survey 3DEP, formerly NED |

The [vendored image decoder](../third_party/stb_image.h) is [stb_image 2.34, revision 1da9ade](https://github.com/nothings/stb/blob/1da9ade1e66195252114f5da497f244704a6c58d/stb_image.h). Its MIT and public domain notices are included in the header. SHA-256 is `dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020`.
