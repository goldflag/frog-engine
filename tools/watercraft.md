# Bay watercraft

[Watercraft](../src/watercraft.cpp) builds six shared meshes and places 31 vessels from the flight clock. The fleet includes 15 cruising sloops, six racing yachts, four motor yachts, a sightseeing ferry, three commuter catamarans and two anchored container ships. These are original generic models and scripted crossings. They do not represent live vessel positions or operating schedules.

## Watching the crossings

During the [Bay flight](../src/bay_flight.cpp), look east of the Golden Gate span at 109 seconds. The red ferry is heading west. At 164 seconds the same ferry is between the camera and the bridge, flanked by sailboats. A commuter catamaran crosses the approach to Alcatraz around 214 seconds. The container ships remain south of the Bay Bridge.

## Geometry and movement

Model coordinates are metres, with the bow along local −Z and the waterline at Y = 0. The [vehicle shader](../shaders/vehicle.vert) applies the per-instance hull colour to faces tagged with bit 24. Material 7 marks the wake. Its U coordinate runs from −1 to +1 across the wake and V from 0 at the stern to 1 at the trailing edge. The mesh sits 20 cm above the water and splits at its centreline so the [foam shader](../shaders/vehicle_blend.frag) can follow the hull without a diagonal kink. The wake turns with the vessel. It has no stored history.

Each moving vessel has its own pair of tangent straights joined by circular turns. A route specifies the two turn centres in Bay chart metres, turn radius, speed in metres per second and initial distance along the circuit. Sampling a timestamp directly gives the same pose whether the camera runs forwards, pauses or rewinds. The routes use fixed speed and sail trim and omit docking, wind, tide and collision response.

## Verifying a route

Run `ctest --test-dir <build-directory> -R '^watercraft$' --output-on-failure`. The [test](../tests/watercraft_tests.cpp) samples an hour of motion, verifies that each circuit closes and checks the ferry's timing on both Golden Gate passes. It covers each sampled pose with a disc enclosing the complete mesh and wake, plus half a second of travel and half a raster cell's diagonal. Keeping those cells occupied across the full lap catches conflicts even when two vessels would reach the same place at different times.

With the [Bay surface data](bay_surface.md) installed, the test also requires every occupied cell to have full water coverage in `bay.water.bin` and zero height in `bay.h16.bin`. Each raster check runs when its file is present. The renderer needs no additional vessel downloads or preprocessing.
