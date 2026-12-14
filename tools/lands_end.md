# Lands End and western Golden Gate Park

The [Bay landmark catalog](../src/landmarks.cpp) has five searchable and selectable places here. The [site models](../src/lands_end.cpp) use metres east, above sea level and south of the Bay origin. They load with the San Francisco city assets. No extra download or mesh pack is needed.

## Reproduce the views

Run these from the checkout root with the [Bay data](bay_surface.md) installed. The [coastal survey](bay_coast.md) enables the detailed offshore rocks and the local ground finish. The commands use a vertical field of view in degrees.

```sh
./run.sh --ground 37.77654241 -122.51328947 1.74 345.051 3.635 --fov 12 --hour 12 --weather fair --clean
./run.sh --at 37.77762761 -122.51402909 35 359.367 -10.6 --fov 31 --hour 15.4 --weather fair --clean
./run.sh --ground 37.77825796 -122.51408776 1.8 277.171 1.04 --fov 35 --hour 11.95 --weather fair --clean
./run.sh --at 37.77974400 -122.51336913 27 325.784 -13.037 --fov 36 --hour 14.1 --weather fair --clean
./run.sh --ground 37.77008529 -122.50907868 1.74 325.008 15.35 --fov 61 --hour 11.2 --weather fair --clean
./run.sh --ground 37.76483325 -122.50903316 1.75 57.031 21.71 --fov 75 --hour 15.4 --weather fair --clean
```

The lower terrace, stairs, impounded water and narrow seawall sit above a smoothed six-metre grid. [Ground queries](../src/geodesy.cpp) raise a low sample only inside the corresponding site sections. The picker intersects the rendered triangles. AGL remains a ground reference and allows the camera to pass through walls and roofs.

## Survey and visual references

Compare silhouettes, paths, material colours and roof breaks with these external photographs.

| Site | Features to compare |
| --- | --- |
| Cliff House | The [Ocean Beach view](https://commons.wikimedia.org/wiki/File:Cliff_House_from_Ocean_Beach.jpg) and [south return](https://commons.wikimedia.org/wiki/File:Cliff_House_south.JPG) show three levels on the bluff. [Point Lobos Avenue](https://www.nps.gov/places/000/cliff-house.htm) meets only the upper floor. The [Sutro wing](https://commons.wikimedia.org/wiki/File:2018_Cliff_House_from_Sutro_Baths,_SF.jpg) has an arched roof and two glass bands. The reconstruction keeps the raised rooftop lettering seen in [2017](https://commons.wikimedia.org/wiki/File:2017_Cliff_House_from_Point_Lobos_Avenue.jpg). |
| Camera Obscura | The [NPS photograph](https://www.nps.gov/places/000/camera-obscura.htm) shows cream paint, pale blue trim, two winding knobs and the projecting sign. The [National Register description](https://npgallery.nps.gov/pdfhost/docs/nrhp/text/01000522.pdf) and [photo set](https://npgallery.nps.gov/pdfhost/docs/nrhp/photos/01000522.pdf) give the bevels, lens housing, exterior lettering and approximate 17½ × 22 ft footprint. |
| Sutro Baths | The [view across the water](https://commons.wikimedia.org/wiki/File:Sutro_Baths_ruins.jpg), [northern basin](https://commons.wikimedia.org/wiki/File:Aerial_view_of_Sutro_Baths_in_San_Francisco.jpg) and [surviving masonry](https://commons.wikimedia.org/wiki/File:Sutro_Baths,_Lands_End,_San_Francisco,_CA.jpg) show the long seawall, gaps between dividers, retaining arc and broken brickwork. |
| Dutch Windmill | The [north mill](https://commons.wikimedia.org/wiki/File:Dutch_Windmill,_Golden_Gate_Park,_San_Francisco.jpg) has a round, dark shingled shaft, domed cap and fantail. The [San Francisco museum account](https://sfmuseum.org/hist/wmill.html) gives a 102 ft sail span and one-foot rib pitch. |
| Murphy Windmill | The [south mill and cottage](https://commons.wikimedia.org/wiki/File:Murphy_windmill.jpg) show an octagonal pink base, open gallery, tapered slate tower and copper cap. [SF Planning landmark 210](https://sfplanninggis.org/docs/landmarks_and_districts/LM210.pdf) and [Public Works](https://sfpublicworks.org/node/34934) describe the brick cottage, paired chimneys, dormers and west entrance. |

Placement draws on the existing building rings, USDA NAIP 60 cm imagery from 29 May 2024 (`m_3712212_se_10_060_20240529.tif`, [Bay source](bay_surface.py)) and [USGS 2016 West Coast lidar distributed by NOAA](https://www.fisheries.noaa.gov/inport/item/48222). The [north tile](https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/6259/20160416_10SEG54154180.copc.laz) covers the cliff and baths. The [south tile](https://noaa-nos-coastal-lidar-pds.s3.amazonaws.com/laz/geoid18/6259/20160416_10SEG54304179.copc.laz) covers the mills. Comparing plan views of the upper returns with the bare-earth grid gave roof, terrace and gallery levels. These measurements guide manually authored geometry.

The reconstruction combines several dates. The small service building beside the north mill follows its footprint. Its gable and window details are inferred. It approximates transitions between surveyed elevations, small utility structures, broken rock, lettering, railings and the current shoreline. Sails are stationary. The cave has a recessed opening with no modeled passage. The pools use fixed elevations of 5.545 and 3.86 m in the local chart. Their water levels do not respond to tides.

## Materials and checks

[Finish 37](../shaders/lagoon.glsl) accepts an upward-facing water plane in any chart. Its sRGB colour specifies the submerged bed. Sun, sky, cloud, wind and rain drive the visible surface. Reflected terrain uses the Bay elevation texture only in the Bay chart. Finish 38 applies aggregate, stains and vertical streaks to exposed masonry using the existing scan array, with procedural shading when scans are absent.

The [site tests](../tests/lands_end_tests.cpp) check catalog positions, source replacement, pick heights, the two pool datums, terrace boundaries and geometry bounds. In a test-enabled build run

```sh
ctest --test-dir .build/release --output-on-failure -R '^(coast|lands_end|landmarks|picking)$'
```
