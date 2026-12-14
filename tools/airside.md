# San Francisco and Haneda airports

The airport scenes use the streamed world and the engine's existing runway data.
Search in the viewer for **SFO International Terminal**, **SFO Control Tower**,
**Haneda Terminal 2** or **Haneda Control Tower**. To frame individual details,
append one of these sets of arguments to the usual viewer command. A 4:3 viewport
works particularly well for the view of the two control towers.

| View | Arguments |
| --- | --- |
| SFO from the southwest | `--at 37.613995 -122.405968 620 80.745 -19.770 --fov 44 --hour 14.1` |
| SFO gate F21 | `--ground 37.621183 -122.390282 7.14 277.524 -6.898 --fov 33 --hour 15.67 --weather fair` |
| International departures at night | `--ground 37.615720 -122.390427 18.7 118.446 4.519 --fov 24.33 --hour 20.42` |
| Haneda towers from the north | `--ground 35.558041 139.781027 1.89 162.011 4.314 --fov 14.643 --hour 14.2 --weather overcast` |
| Haneda Terminal 2 folded roof | `--ground 35.548934 139.789021 26.7 102.423 -3.505 --fov 35.1 --hour 15.81` |
| Haneda apron after dark | `--ground 35.552985 139.789025 1.63 192.510 2.831 --fov 36 --hour 19.54 --weather rain` |

## Scope and placement

Both airports are visual approximations for simulation. Each uses one local frame,
aligned with its runways. The airport chart projects to the landmark tangent plane
at mesh creation. The individual piers, terminals, towers and adjacent structures
enter the existing landmark visibility, picking, shadow and reflection passes. The
terminal exclusions remove only the selected city proxies on both levels of detail.
The shared airport grade replaces building heights in the elevation mosaic beneath
the concourses and aircraft. The measured runway grades still take precedence.

Gate occupancy, aircraft dimensions and liveries, ground services, traffic and
lighting are illustrative. The stands are a selected subset of the available gates.
The layouts combine survey dates and later terminal alterations, and the parked
aircraft are stationary. Use the airport test with the installed runway data to
check that all stands are disjoint, every aircraft fits its stand, the landmarks
clear each runway and the CPU grade agrees with the placement table. The test
also covers startup before any city pages arrive.

```sh
cmake --build build --target airside_tests
ctest --test-dir build -R '^airside$' --output-on-failure
```

## Measurements and reference material

* Plan positions, pier directions and taxiway checks use
  [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via
  [OpenFreeMap](https://openfreemap.org/) under the ODbL. The
  [vector tile notes](vector_tiles.md) describe source attribution and conversion.
* SFO elevations and plan dimensions were measured against USGS 3DEP LiDAR
  [CA CaliforniaGaps 3 B23](https://s3-us-west-2.amazonaws.com/usgs-lidar-public/CA_CaliforniaGaps_3_B23/ept.json).
  [SFO](https://www.flysfo.com/fil/node/15364) describes the 221-foot tower and
  illuminated vertical feature. [SOM](https://www.som.com/projects/san-francisco-international-airport-international-terminal/)
  documents the three vaults over the departures hall.
* Haneda dimensions are derived from selected footprints and height measurements
  in the [2025 Tokyo Ota City model](https://www.geospatial.jp/ckan/dataset/plateau-13111-ota-ku-2025).
  Source material © the local authority, provided by Japan's Ministry of Land,
  Infrastructure, Transport and Tourism,
  [Project PLATEAU](https://www.mlit.go.jp/plateau/site-policy/),
  [13111 building LoD2](https://api.plateauview.mlit.go.jp/datacatalog/3dtiles/13111-bldg-lod2-latest/tileset.json),
  [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). The measurements
  were converted to local metres, simplified and used to construct new geometry.
  [Yasui Architects](https://www.yasui-archi.co.jp/en/design-dialogue/tokyo-international-airport-new-control-tower-hereafter-referred-to-as-the-new-control-tower/)
  gives the control tower profile. Haneda's project drawings locate the
  [Terminal 2 connector](https://tokyo-haneda.com/site_resource/whats_new/pdf/000015899.pdf)
  and [Terminal 1 satellite](https://www.tokyo-haneda.com/site_resource/whats_new/pdf/000017638.pdf).
  The [JSCE drawing](https://www.jsce.or.jp/library/eq10/proc/00127/46A-3-1737.pdf)
  establishes the spacing and spans of the Sky Arch.
* Photographs were visual references only. Useful comparisons include
  [SFO departures](https://commons.wikimedia.org/wiki/File:International_Terminal_of_San_Francisco_International_Airport.jpg),
  [SFO at night](https://commons.wikimedia.org/wiki/File:San_Francisco_International_Airport_Night_2023.jpg),
  [Haneda control towers](https://commons.wikimedia.org/wiki/File:Haneda_Airport_01.jpg),
  [Haneda Terminal 2](https://commons.wikimedia.org/wiki/File:Haneda_Airport_Terminal_2_International_Flight_Facilities%2C_Tokyo%2C_Japan.jpg)
  and [the Haneda apron](https://commons.wikimedia.org/wiki/File:Tokyo_International_Airport_Terminal_2_Apron_%282023_Feb%29.jpg).
