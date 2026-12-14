# Streaming terrain tiles

The globe has a resident base map. Each downloaded tile adds colour and relief together. The local cache is checked first, then any read-only tiles in `data/starter`, then HTTPS if the viewer is online. Offline mode issues no network requests and makes no changes to either store. A missing or rejected tile leaves the coarser layer visible.

## Scheduling and limits

[TileSet](../src/tiles.cpp) updates the view every 100 ms in flight and immediately on a jump. It requests at most 112 colour and elevation pairs. First come the tiles under the camera, coarse to fine so a new destination gets usable coverage early. Other requests fill the view cone and nearby ground. Fully covered cells inside the regional Alps and Bay layers need no replacements. Each level uses a sliding 7 × 7 window inside an 8 × 8 page table. The 640 entries for ten levels take 10 KiB per frame.

The CPU and GPU each keep at most 160 decoded pairs (60 MiB each). Up to three pairs upload in a frame. Pages fade in over 0.4 seconds and blend toward the next available parent along missing edges. The same page weights apply to camera height queries, vertex displacement and patch culling. The viewer can still load an older cache ending at zoom 13 and fill the two finer levels as they become available.

[TileIO](../src/tile_io.hpp) accepts the current missing tiles in priority order. A new request replaces old work, including stale decoded tiles. Two workers service local reads and image decoding before starting new downloads. Each worker reuses HTTP connections and checks for cancellation during transfers. Apple and Linux builds use libcurl 7.66 or newer. Windows builds use WinHTTP.

- Each request keeps up to 512 distinct valid keys. At most 32 decoded or in-flight tiles occupy the queue. A decoded tile uses 384 KiB, so the queue holds at most 12 MiB of decoded pixels. Decoder scratch space, compressed HTTP bodies, resident tiles and GPU storage are separate.
- The writable cache defaults to 1 GiB of compressed tile files. A background worker inventories it on startup. Recent reads update file timestamps at most once a minute. Oldest files are evicted in batches. A zero budget disables new disk writes. The packaged tiles have their own read-only directory.
- A failed download backs off for 2 to 64 seconds per key. Repeated connection failures slow down requests across keys. HTTP 429 or 503 pauses new downloads for at least 30 seconds. Offline misses are retried after 30 seconds if still requested.
- `hits` counts successful disk or packaged reads, `downloads` counts successfully decoded network pairs, `bytes` measures compressed HTTP bodies, and `failures` counts corrupt local records or unsuccessful network pairs. A normal offline miss does not count as a failure.

## Coordinates and format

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
cmake --build .build/release --target tiles_tests stream_tests tile_io_tests
ctest --test-dir .build/release -R '^(tiles|stream|tile_io)$' --output-on-failure
.build/release/tile_io_tests --live
```

The default tests cover tile selection, date-line wrapping, local chart coverage, parent fallback, streaming and eviction. Synthetic records include a fractional elevation and a below-sea-level sample. The tests exercise short and damaged records, mismatched keys, seed fallback, request replacement, local priority, backpressure and the disk budget. The optional live test requests one Alpine pair, repairs a corrupted file, reopens the cache offline and compares every decoded colour and height.

## Credits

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
