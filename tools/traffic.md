# San Francisco traffic

[Traffic](../src/traffic.cpp) generates light traffic from the flight clock. Scrubbing, pausing and rendering the same timestamp reuse the same poses, models and paint. The meshes and lane samples are built once. No network request or additional bake is required.

## Routes

- The [bridge model](landmarks.md) supplies the actual ends of each carriageway panel, including width, grade, lane count and direction. Joining panels by their shared cross sections makes the paths independent of render group order. The [Golden Gate Bridge District](https://www.goldengate.org/bridge/bridge-operations/) varies its lane assignments over the day. The flight uses three lanes in each direction on opposite sides of a fixed median.
- Traffic on the western Bay Bridge heads into San Francisco on the upper deck. The [Metropolitan Transportation Commission's lane diagram](https://mtc.ca.gov/sites/default/files/meetings/attachments/6498/6a_26_0047_3_Toll_Bridge_Asset_Mgmt_Plan_0.pdf#page=21) shows the two decks. Vehicles use both carriageways east of Yerba Buena Island. The lower western deck and the tunnel interior are omitted. At the ends of the mesh vehicles continue under the terrain to enter and leave the view.
- A 974 m circuit follows First, Folsom, Fremont and Mission streets. It runs under both ends of Salesforce Transit Center. Four control points approximate turning lanes from the transportation layer in OpenFreeMap's zoom 14 tiles. The quarter-turn curves use 12 m setbacks. Vehicles slow to 4.7 m/s through bends, then accelerate toward 10.4 m/s. The [local elevation grid](bay_surface.md) supplies the front and rear contact heights.

The model uses stable spacing offsets in each lane. The traffic mix, density and speeds are procedural. There are no live traffic data, lane changes, signals, parking or traffic interactions. Vehicle shapes are original, generic flight-scale meshes. The wheels are fixed to the bodies. The renderer places the models with their axles aligned to roadway heights, with no suspension animation or side-to-side road camber.

## Sources and checks

Street coordinates and bridge alignments use [OpenFreeMap](https://openfreemap.org/) and [OpenMapTiles](https://openmaptiles.org/), with data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under the [ODbL](https://opendatacommons.org/licenses/odbl/1-0/). The local edits consist of lane offsets, turn curves and roadway elevation fits. Preserve these credits with captures.

The [CPU tests](../tests/traffic_tests.cpp) check wheel contacts, light orientation, triangle winding, body bounds, bridge travel direction, replay after reordering and vehicle separation. The motion checks compare frames a thirtieth of a second apart. With the Bay elevation grid loaded, every car that enters or leaves the sample must be below ground at that instant. Pass the data directory as the test's first argument to include this check and the downtown circuit.
