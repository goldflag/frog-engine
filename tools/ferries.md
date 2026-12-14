# River traffic

[The city fleet](../src/ferries.cpp) places 43 passenger boats on six circuits. Each boat follows the flight clock, including during pauses and rewinds. The routes and paint schemes are illustrative. The engine uses no live vessel positions or timetables.

| Waterway | Boats | What to look for |
| --- | ---: | --- |
| Thames | 15 | White saloon cruisers, open sightseeing launches and low catamarans between Lambeth and Wapping. A catamaran passes under Tower Bridge at 52 seconds in the London flight. |
| Seine | 11 | Glass-roofed shuttles and excursion launches with a shaded aft deck. They turn near the Eiffel Tower and west of Île de la Cité. |
| Hudson, Upper New York Bay and East River | 11 | Blue-hulled water taxis on either side of Lower Manhattan and two orange double-ended ferries west of Governors Island. |
| Tokyo Bay and Sumida | 6 | Water buses with swept windscreens and ribbed silver canopies. |

## Visual references

The [London Eye stern view](https://commons.wikimedia.org/wiki/File:London_Eye_and_a_boat_going_down_the_Thames.jpg) guided the cruiser's aft railings, paired life rafts and roof equipment. The [Tower Bridge aerial](https://commons.wikimedia.org/wiki/File:Tower_Bridge_%28aerial_view%29.jpg) shows the scale of the excursion boats and their open upper decks. The [Thames Clippers fleet](https://www.thamesclippers.com/whats-on-board/fleet) informed the lower commuter profile.

The other models draw on [Batobus glazing](https://batobus.com/fr/informations-pratiques), [Vedettes de Paris excursion boats](https://www.vedettesdeparis.fr/wp-content/uploads/2024/01/DOSSIER-PRESSE-2024_compressed.pdf#page=6), the [26 m New York commuter catamaran](https://www.incatcrowther.com/ships/ferries/commuter/ic16019/), [NYC DOT's orange ferries](https://www.nyc.gov/html/dot/html/ferrybus/ferry-facts.shtml) and the [Tokyo Cruise fleet](https://www.suijobus.co.jp/ship/). All eight meshes are built from geometry in code.

## Placement and motion

[The sampling function](../src/ferries.hpp) appends positions in metres east and south of the camera. The vertical coordinate is an absolute water level, 28.5 m above sea level on the Seine and zero on the tidal routes. Model indices start at zero within the city fleet. The bow faces local −Z.

Each route has geographic control points and a lane offset in metres. The two lanes stay to starboard, narrow through bridge openings and widen for turns. A cubic Hermite curve joins the points with shared velocities. The boat slows to 58% of cruising speed for the return bend. Heading follows the derivative of that same curve. Each departure has a fixed time offset.

The wake uses the [same material and UV convention as the Bay boats](watercraft.md#geometry-and-movement). Its footprint turns with the hull and retains no trail history. The shorter wake on the slower Paris launch fits inside the Seine bends. The simulation omits berthing, tides and interactions with other traffic.

## Checks

Build the `ferry_tests` target, then run `ctest --test-dir .build/release -R '^ferries$' --output-on-failure` with your build directory. The [test](../tests/ferry_tests.cpp) checks triangle winding, normals, paint and wake coordinates. It samples 50 minutes of travel at one-second intervals, checking continuous movement, separation, circuit closure, replay and camera-relative placement.

When the [city starter pages](vector_tiles.md#source-and-attribution) are present, the test reads zoom 14 water masks and bridge spans through the offline reader. It samples each hull rectangle and expanding wake, checks deck clearance including the approach slopes, and tests pier positions from the [deck shader](../shaders/deck.vert). Tower Bridge has hand-built piers checked separately. The output reports missing pages so a run without local map coverage is visible.

Map coverage comes from [OpenFreeMap](https://openfreemap.org/) and [OpenMapTiles](https://www.openmaptiles.org/), with data from [© OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
