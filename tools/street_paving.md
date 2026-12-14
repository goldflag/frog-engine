# Street surfaces and kerbside objects

The [vector decoder](../src/vector_ground.cpp) reads transportation lines and pedestrian areas from the existing [city pages](vector_tiles.md). The viewer needs no extra street download. [San Francisco](bay_streets.md) uses its own indexed network and shares the pavement filtering, utility covers and drain routines.

## What comes from the map

The map supplies the centre lines, direction and road classes. Widths, the number of lanes, crossing positions, surfacing and roadside equipment are estimates. Where a tile supplies a precise surface tag, asphalt, loose surfaces and setts take precedence over district defaults. A generic paved tag still allows a limited sett treatment on smaller streets around Montmartre, SoHo and central Milan.

The [tile worker](../src/street_paint.cpp) joins compatible ends, finds at-grade branches and projects the width and angle of the crossing street into each approach. Short segments can inherit markings from up to eight neighbouring segments within 26 m on the same page. Corners, divided streets, grade-separated roads and a crossing at a tile edge can still be ambiguous. Crossings and traffic rules are illustrative, so a rendered stripe is unsuitable as a surveyed training label.

[Walking routes](pedestrians.md) can use mapped footways. The decoder excludes elevated paths and stair flights from ground-level routes. Kerb faces, ramps, step edges and tactile panels are shaded into the terrain. These details leave the terrain height and the contact planes beneath people and cars unchanged. [Furniture](../src/street_furniture.cpp) has real geometry, receives a local slope estimate and shares the existing [street traffic](street_life.md) draw budget. It appears within 98 m when traffic is enabled.

## Page layout and fallback

The 512 × 512 lookup still stores a one-based line number in bits 0–15 and the skyline height in bits 21–31. When the height is nonzero, bits 16–20 hold the building swatch. Where height is zero, bits 16–18 hold a regional paving style and bits 19–20 hold pedestrian area coverage. Zero coverage leaves the original terrain visible.

The CPU keeps the full seed for traffic. Its GPU copy uses the fourth line word for a way swatch, surface flags, region and a range of up to seven [crossing records](../shaders/road_markings.glsl). Approaches occupy the unused tail of the 131,072-word street slot. If that space runs out, the affected roads keep their ordinary lane paint. There are no new descriptors, page textures or runtime network requests.

The [32-layer material pack](materials.md) includes paving stones and cobbles. A 16-layer pack uses the existing asphalt and concrete plus procedural joints. A missing pack uses procedural surfaces throughout. Regional guardrails, bins, hydrants, bollards and post boxes are generated on startup.

## Visual checks

With the starter tiles and a release build, compare these views in clear weather and rain.

```sh
.build/release/frog --offline --wait-tiles 8 --ground 40.75810 -73.98534 1.69 -129.39 -13 --fov 60 --hour 13.65
.build/release/frog --offline --wait-tiles 8 --ground 51.51510 -.1419415 17 -6 -41 --fov 62 --hour 13.85
.build/release/frog --offline --wait-tiles 8 --ground 48.88456 2.338051 1.73 -42.12 -6 --fov 58 --hour 13.65
.build/release/frog --offline --wait-tiles 8 --ground 35.69982 139.77160 1.69 -153.24 -13 --fov 60 --hour 13.65
```

These photographs informed the proportions and materials. The pictures remain on their source sites. Each file page identifies the photographer and licence.

| Location | Features to compare |
| --- | --- |
| New York | [Broadway](https://commons.wikimedia.org/wiki/File:Times_Square_looking_south_from_46th_Street.jpeg), [crossing paint](https://commons.wikimedia.org/wiki/File:NYC%2C_Summer_Streets_%281%29.jpg), [SoHo](https://commons.wikimedia.org/wiki/File:NYC%2C_Soho_streets.jpg) and a [Manhattan hydrant](https://commons.wikimedia.org/wiki/File:Black_fire_hydrant_Manhattan_%28w_56th_Street%29_May_2023.JPG) show slab spacing, wheel wear and the dark barrel with a bright bonnet. |
| London | [Regent Street](https://commons.wikimedia.org/wiki/File:Crossroads_on_Regent_Street_-_geograph.org.uk_-_7544349.jpg), [a crossing warning](https://commons.wikimedia.org/wiki/File:London_Look_Right.jpg) and a [Fleet Street pillar box](https://commons.wikimedia.org/wiki/File:FleetStreetPillarBox.jpg) show the kerb texture, warning letters and post box profile. |
| Oxford Circus | [The original crossing](https://commons.wikimedia.org/wiki/File:Oxford_Circus_-_New_crossing_-_geograph.org.uk_-_1568709.jpg) and [the diagonal path](https://commons.wikimedia.org/wiki/File:Oxford_Circus%2C_November_2009.jpg) show the buff surface and inlaid studs. The [pedestrianised street](https://commons.wikimedia.org/wiki/File:Oxford_Street%2C_John_Lewis_after_pedestrianisation.jpg) retains asphalt. [London City Hall](https://www.london.gov.uk/mayor-london-marks-momentous-new-era-for-oxford-street-as-it-goes-traffic-free) describes the change in traffic. The [site treatment](../shaders/oxford.glsl) alters only the material. |
| Paris | [A crossing apron](https://commons.wikimedia.org/wiki/File:ATTENTION_DOUBLE_SENS.jpg), [Montmartre paving](https://commons.wikimedia.org/wiki/File:Rue_pav%C3%A9e_de_Montmartre%2C_Paris_%2816451353630%29.jpg), [bollards](https://commons.wikimedia.org/wiki/File:Cit%C3%A9_Aubry_%28Paris%29%2C_potelets.jpg) and a [bag holder](https://commons.wikimedia.org/wiki/File:Paris_Poubelle_738.jpg) show the dark continuous footway, stone channel and local furniture. |
| Tokyo | [A Shinjuku road](https://commons.wikimedia.org/wiki/File:A_road_of_Shinjuku.jpg), [a crossing](https://commons.wikimedia.org/wiki/File:Shinjuku_4-ch%C5%8Dme_intersection_-01.jpg) and a [green guardrail](https://commons.wikimedia.org/wiki/File:-1_Kilopost_of_Tokyo_Route_430.jpg) show the white bars, line spacing and arched railing profile. |

The [street paint test](../tests/street_paint_tests.cpp) covers branch continuity, separation, surface selection, path priority, plaza encoding, furniture clearance and packed page limits.
