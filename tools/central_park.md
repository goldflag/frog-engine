# Central Park at walking height

Five [landmarks](../src/central_park.cpp) in Manhattan share their local water levels with the engine's inland lakes. The deck surfaces, pedestrian routes and picking queries use the same anchors. The paths through Bethesda Terrace follow the lower arcade where two storeys overlap. The upper drive and the vault remain visible and pickable. People, skiffs and seasonal conditions are illustrative.

## Terrain and canopy

The City of New York commissioned Quantum Spatial to survey the five boroughs in 2017. The [NOAA Office for Coastal Management catalogue](https://www.fisheries.noaa.gov/inport/item/64728) documents the survey and lists no access restrictions. The [Digital Coast bulk archive](https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/9306/index.html) provides the orthometric elevations used here. Coverage dates to 2017 and may differ from current conditions. This visual approximation is unsuitable for navigation or engineering.

[The generator](central_park.py) checks the SHA-256 digest of each of the 15 source tiles. It separates ground and water returns from the vertically dispersed returns typical of foliage. It estimates crown locations and heights from local maxima. Overlapping branches, bare crowns and elevated structures can produce missed or spurious peaks. Species are inferred. The engine filters out conflicting trees on paths, structures and open water.

The optional `data/central-park.bin` holds an 832 by 4,096 metre rectangle aligned to the park. The FCP2 header stores two little-endian counts and an FNV-1a checksum. It precedes a grid of 208 by 1,024 unsigned 16-bit elevations at 4 metre spacing in sixteenths of a metre. The next 21,519 records each store two metre coordinates and a profile as three little-endian 16-bit words. Profile bits 0–7 give height in quarter metres and bits 8–10 estimate spread. Older FCP1 files contain heights alone.

The original 13,704 tree peaks retain their positions and heights. The baker estimates spread from the canopy around each peak. A second pass groups unclassified returns from 0.55 to 4.55 metres above terrain into four height bands. Local maxima of density and vertical variation suggest 7,815 shrub patches. A height below 3.75 metres selects a low patch. This estimate can include small structures or the lower branches of taller trees. Along the water, some peaks correspond to overhanging leaves. The reader checks for a clear, vegetated bank within 4.8 metres before rejecting such a peak. An inferred root stays in the same streamed tile.

The custom models supply the stairs, the drive above the arcade and the lakeside dining platform. Local cuts prevent the coarser terrain from filling those spaces.

At [Wollman Rink](https://www.centralparknyc.org/locations/wollman-rink) the survey follows the sloping observation deck. Buildings in the survey rectangle retain the standard five-metre map fallback for grouped outlines that lack an explicit height. This prevents the city estimator from adding office floors to low pavilions. Individually tagged heights are preserved.

The [survey reader](../src/park_survey.cpp) blends elevations into ordinary terrain tiles and substitutes canopy positions on the vector workers. Missing or corrupt surveys leave the normal tiles in use. The runtime has no extra library or network dependency. Like the other generated terrain data, this binary is ignored by Git. It ships with desktop packages when present.

Run `uv run tools/central_park.py` from the checkout to build the binary with the pinned Python dependencies. The first run uses curl to download the LAZ files into `.build/central_park/source`. To check a rebuild against the installed binary using previously downloaded files, run `uv run tools/central_park.py --offline --verify`.

## Evidence and interpretation

Source positions and paths come from [OpenFreeMap](https://openfreemap.org/) with data from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The [City of New York's 2022 orthophotography](https://tiles.arcgis.com/tiles/yG5s3afENB5iO9fj/arcgis/rest/services/NYC_Orthos_2022/MapServer) helped check the footprint alignment. The photographs below informed the hand-built models and procedural finishes. The engine ships no reference photographs.

| Place | Details to compare |
| --- | --- |
| Bow Bridge | The [Historic American Engineering Record](https://tile.loc.gov/storage-services/master/pnp/habshaer/ny/ny1500/ny1587/data/ny1587data.pdf) gives the 87 ft 4 in span. The shallow ribs, urns, timber boards and pierced ironwork follow the [view across The Lake](https://commons.wikimedia.org/wiki/File%3ABow_Bridge_over_the_Lake%2C_Central_Park%2C_Manhattan%2C_New_York.jpg) and [detail photographs](https://historicbridges.org/bridges/browser/?bridgebrowser=newyork%2Fcpbowbridge%2F). |
| Gapstow Bridge | A 44 ft chord and 12 ft rise set the [stone arch](https://centralpark.org/bridges-of-central-park/gapstow-bridge/). The [view across The Pond](https://commons.wikimedia.org/wiki/File%3ACentral_Park_looking_north_toward_Gapstow_Bridge.jpeg) shows the irregular masonry and vines. Dated captures change leaf colour and coverage. |
| Bethesda Fountain | [Emma Stebbins' sculpture](https://commons.wikimedia.org/wiki/File%3AAngel_of_the_Waters%2C_Bethesda_Fountain%2C_Central_Park%2C_Manhattan%2C_New_York.jpg) and the [lake-facing plaza](https://commons.wikimedia.org/wiki/File%3ABethesda_Fountain_and_the_Lake%2C_Central_Park%2C_Manhattan%2C_New_York.jpg) informed the [bronze tiers](../src/bethesda.cpp), lily plantings and circular coping. The moving ribbons of water shut off in the dormant season. Reflections of the tiers in the raised basin use a simplified radial profile. |
| Bethesda Terrace | The [Conservancy](https://www.centralparknyc.org/locations/bethesda-terrace) and its [restoration report](https://assets.centralparknyc.org/pdfs/annual-reports/2007-report.pdf#page=9) describe the tiled ceiling. The 49 suspended fields carry an original [glazed pattern](../shaders/tilework.glsl) inspired by the [arcade photograph](https://commons.wikimedia.org/wiki/File%3ABethesda_Terrace_Arcade%2C_Central_Park%2C_New_York_City%2C_20231002_1841_1887.jpg). |
| Loeb Boathouse | The [waterfront façade](https://commons.wikimedia.org/wiki/File%3ANYC_The_Lake_boathouse.jpg) and [restaurant at dusk](https://commons.wikimedia.org/wiki/File%3AThe_Loeb_Boathouse_in_Central_Park_-_panoramio.jpg) informed the [standing seams, awnings, colonnade and open dining gallery](../src/boathouse.cpp). The rental boats are moored to the south of the gallery. |

## Comparison cameras

The rows look toward Bow Bridge, Gapstow Bridge, the fountain, the arcade and the boat landing, in order. Save the CSV and pass it to `--cameras`. The poses approximate the photographs. Seasons and local weather change the appearance of the trees and water.

```csv
lat_deg,lon_deg,height_m,reference,yaw_deg,pitch_deg,vfov_deg,hour,world_s,weather
40.77566553,-73.97232384,1.6,agl,77.605,2.173,29.55,16.5,4.0,fair
40.76652768,-73.97364696,1.67,agl,340.716,3.799,33.16,10.38,4.0,fair
40.77394885,-73.9710158,6.15,agl,20.669,-4.826,29.64,14.38,4.0,clear
40.77369179,-73.97106791,1.91,agl,18.002,5.8,53.52,17.12,17.0,fair
40.7749324,-73.96930394,1.966,agl,55.081,2.15,32.0,16.04,4.0,fair
```

Build the `central_park_tests` target and run `ctest --test-dir .build/release -R '^central_park$' --output-on-failure` with the chosen build directory. The [checks](../tests/central_park_tests.cpp) cover valid geometry, bridge clearances, height and picking consistency, walk routes and the triangle budget. With the optional asset installed, they also read the starter tiles and exercise missing, truncated and corrupted survey files.
