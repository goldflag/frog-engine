# Traffic in streamed cities

[StreetLife](../src/street_life.cpp) uses the same zoom-14 [vector streets](vector_tiles.md)
and lane widths as the [street surface renderer](street_paving.md). It joins aligned segments,
keeps one-way directions, rounds bends and places the two axles of nearby vehicles on the
terrain. Two-lane collectors can split into one-way approaches. The tile cache holds local
metres, so a change of render origin leaves the traffic clock and paint choices intact.

The renderer adds local buses and taxis, moving and parked cars, signals, lights and
bollards to the shared vehicle buffer. Near the camera, curved body panels, wheel arches,
destination displays and windscreen interiors carry the detail. The original car fleet
takes over at intermediate distances. Small silhouettes cover the far streets. Only
the nearest visible groups are admitted, up to 1,500 instances and 350,000 triangles.
Traffic stops above 2,050 metres over the local surface.

## Street-level detail

The car and bus bodies share a set of transverse sections. The wheel openings
follow the actual tyre radius, with a rolled edge and a recessed wheel tub.
The [contact shader](../shaders/vehicle_blend.frag) reads both axle positions
from the existing underbody quad. A bus has an offset rear axle. The four
contact patches stay aligned as the vehicle climbs or descends a street.

[Coachwork](../shaders/coachwork.glsl) uses the [shared reflection model](../shaders/glazing.glsl)
for the nearby painted panels and windows. The [vehicle vertex shader](../shaders/vehicle.vert)
uses the free texture coordinates on painted panels to interpolate their normals.
Glass keeps local aperture coordinates for the reflection, seat silhouettes,
wiper sweep and dashboard. The cabin is an opaque approximation with parallax.
Wheel spokes use a stationary pattern. Registration characters are synthetic.

Only the low 24 bits of the instance tint supply the paint colour. Four more bits
select the registration and driver variation. The remaining bits indicate a blue
plate edge, a yellow rear plate, right-hand drive and parking. The [light grid](../src/street_lights.cpp)
uses the parking flag to suppress projected headlights. A left-running street
uses buses with the passenger doors on the left.

## Comparing stills

These photographs guided the model proportions, street composition and wet-weather
lighting. The examples pair similar street conditions. Camera positions, traffic,
signage, weather and dates differ from the photographs.

| Reference | What to inspect in the render |
| --- | --- |
| [Times Square traffic](https://commons.wikimedia.org/wiki/File:Times_Square_traffic.jpg) and [pedestrianised Broadway](https://commons.wikimedia.org/wiki/File:TSq_Bwy_pedestrianized_jeh.jpg) | Yellow taxis and dark private vehicles share Seventh Avenue. The pedestrian corridor stays clear. Check the roof signs, staggered headlights and tyre contact in the foreground. |
| [Regent Street in the rain](https://commons.wikimedia.org/wiki/File:Regent_Street_In_The_Rain.jpg) and [rain through a London windscreen](https://commons.wikimedia.org/wiki/File:London_street_in_the_rain_%28Unsplash%29.jpg) | Two window bands, a red waist and an amber route number distinguish the double-decker. In rain, headlamps make elongated reflections on the road. |
| [Boulevard Haussmann at Rue de Rome](https://commons.wikimedia.org/wiki/File:Angle_Boulevard_Haussmann-Rue_de_Rome_%C3%A0_Paris_%28septembre_2023%29.jpg) | Compare lane spacing, the line of black kerbside lanterns and gaps left for cross traffic. |

The following close views use original geometry. The photographs served as
visual references and are not distributed with the engine.

| Reference photograph and photographer | Details to compare |
| --- | --- |
| [New York taxi van](https://commons.wikimedia.org/wiki/File:NYC_Taxi_Nissan_NV200.jpg) by Jason Lawrence | The yellow front wings wrap around the lamps. Look for the sliding door, roof sign and shadow immediately under each tyre. |
| [Black cab at Piccadilly Circus](https://commons.wikimedia.org/wiki/File:Black_LEVC_TX_taxi_Piccadilly_Circus_2024-03-06.jpg) by Adrian Scottow | The pale reflections cross the dark bonnet and upright glass. Check the round projector surrounds and raised roof. |
| [Route 12 on Regent Street](https://commons.wikimedia.org/wiki/File:TFL_bus_route_12_on_Regent_Street.jpg) by Leif Jørgensen and [the rear on Henrietta Place](https://commons.wikimedia.org/wiki/File:12_bus_on_Henrietta_Place_2025-10-09.jpg) by TheGoanProphetCatholic | Compare the curved panoramic glass, two rows of seating, wide folding doors and rear ventilation grilles. |
| [Tokyo hire car at Aoyama](https://commons.wikimedia.org/wiki/File:Daiwa_Taxi_142_Toyota_JPN_Taxi_at_Aoyama_1-chome_Crossing_Tokyo.jpg) by Benespit | Look for narrow rear pillars with tall lamps, dark paint and a short bonnet. |

Use a local vector and terrain starter with the release viewer. The following commands
assume the repository root and a Vulkan environment. Add 15 seconds to compare opposite
signal phases, or repeat at the same time to check the same traffic after a camera change.

```sh
mkdir -p .build/streets
street_still() {
    name=$1
    shift
    .build/release/frog --offline --wait-tiles 10 --clean --size 1440x900 \
        --still ".build/streets/$name.png" --ground "$@"
}
street_still taxi 40.75813 -73.98549 1.7 45 2 --fov 46 --time 0 --hour 16.2 --weather fair
street_still rain 40.7581 -73.9855 1.7 23 4 --fov 63 --time 2 --hour 19 --weather rain
street_still bus 51.512015 -0.139675 1.7 158 4 --fov 57 --time 0 --hour 14.2 --weather broken
street_still regent 51.5115 -0.13915 1.8 332 3 --time 21.5 --hour 19.6 --weather rain
street_still paris 48.8731 2.33234 1.7 285 6 --time 0 --weather broken
street_still cab 51.51202659 -0.13965045 1.48 198.76 -5 --fov 35 --time 7 --hour 14 --weather broken
street_still busdoors 51.51203505 -0.13989611 1.73 130.81 2 --fov 38 --time 1.5 --hour 15 --weather fair
street_still tokyo 35.65950291 139.70045113 1.62 187.62 -6 --fov 36 --time 29.5 --hour 15.4 --weather fair
street_still van 40.72235923 -74.00107415 1.65 350.96 -4 --fov 41 --time 12 --hour 19.2 --weather rain
```

## Limits and checks

Traffic is illustrative. The simulation clock drives coordinated queues and departures
on a 30-second cycle. The engine estimates regional driving sides, traffic densities,
signal locations and vehicle mixes. It has no live road feed, transit timetable or
turn-by-turn navigation. Open route ends and tile boundaries can introduce or remove
vehicles. Short disconnected streets and obstructed lanes can have only parked cars.
Water, building and road masks reject unsuitable positions. At an ambiguous wheel
position the engine tests the building's actual outline. Roads crossing mapped water
do not carry this layer of traffic.

The [offline test](../tests/street_life_tests.cpp) checks mesh winding, glazing
coordinates, wheel contact, bus door placement, parked headlights, lane directions,
grades, motion, signal phases, vehicle separation, clock replay, chart rebasing and
draw budgets. It also checks vehicles against the decoded streets in each of the four
cities when that city's starter tile is installed.

```sh
cmake --build .build/release --target street_life_tests
ctest --test-dir .build/release -R '^street_life$' --output-on-failure
```
