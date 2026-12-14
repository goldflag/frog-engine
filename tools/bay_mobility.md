# San Francisco street life

[BayMobility](../src/bay_mobility.cpp) uses the offline [Bay street catalogue](bay_streets.py),
local terrain, building footprints and [tree inventory](bay_trees.md). No network
connection is needed to watch the same traffic again. The coordinates below show the
Hayes and Steiner stop, a local bus and a wet crosswalk on Valencia, respectively.

```sh
./run.sh --offline --ground 37.77576000 -122.43292034 1.75 193 15 --fov 49 --hour 11.55 --time 5 --weather fair --paused
./run.sh --offline --ground 37.78010952 -122.42046754 1.66 14.02 0 --fov 48 --hour 10.3 --time 7 --weather fair --paused
./run.sh --offline --ground 37.76319252 -122.42179236 1.65 37 -5 --fov 51 --hour 18.6 --time 22 --weather rain --paused
```

Omit `--paused` for motion. Use `--no-traffic` for the same views without this layer.

## What moves

Road directions, widths and available names come from the street pack. The route builder
joins split segments, honors one-way streets and finds closed paths with straight passages
and right turns. It reserves the space swept by the vehicles through bends. Long buses
use the subset with sufficient room. Unconnected roads and tight corners can remain
empty. The bridge fleet and the existing downtown circuit keep their own routes.

The signal clock repeats every 32 seconds. Crossing traffic starts half a cycle later.
A pedestrian can cross on the opposing phase when the turning path is clear. Other
[walkers](pedestrians.md) stay on the sidewalks. Absolute world time determines the
location, queue progression and signal color even after jumping across the city.
Rain changes the pedestrians' clothes and use of umbrellas.

Parked cars follow the curb, including the 6.144 m spacing of painted stalls on
tertiary streets. Intersections, mapped obstructions and the Steiner garage cuts stay
clear. Four terrain samples set each near vehicle's pitch and roll. Local caching
keeps the preparation of parked cars, fixtures and walking routes out of most frames.
The [shared vehicle renderer](street_life.md) admits at most 1,500 local vehicles
and fixtures and 350,000 triangles, with priority for nearby objects.

Signal locations and timings, parking vacancies, pedestrian counts, transit service
and most driveway gaps are estimates. Bus routes are fictional. The overhead trolley
network and the full range of bike and parking restrictions are absent. For synthetic
imagery, treat traffic as generated scene content. Street names can be missing where
the source label could not be matched to a segment.

## Photo comparisons

- [Alamo Square](https://commons.wikimedia.org/wiki/File:Alamo-square-painted-ladies-and-apartment-building.jpg),
  [Valencia Street](https://commons.wikimedia.org/wiki/File:Center_bikeway_on_Valencia_Street,_August_2024.jpg)
  and [Powell Street](https://commons.wikimedia.org/wiki/File:San_Francisco_%28CA%2C_USA%29%2C_Powell_Street_--_2022_--_2910.jpg)
  guided curb spacing, gaps between parked vehicles and tire contact on steep blocks.
- [Fourth and Market](https://commons.wikimedia.org/wiki/File:Market_St_at_Fourth_St_in_San_Francisco_with_streetcar_and_ETI_trolleybus_%282011%29.jpg)
  guided the silver body, dark glazing and red upper stripe of the local bus.
- [An all-way stop](https://commons.wikimedia.org/wiki/File:All-way_stop_intersection_in_San_Francisco.jpg)
  and [Sacramento Street](https://commons.wikimedia.org/wiki/File:Sacramento_St.,_SF_sign.JPG)
  show the small companion plaque below the octagon and black lettering on white street signs.
- [A parking meter](https://commons.wikimedia.org/wiki/File:Parking_meter_568_47610.jpg)
  and [an auxiliary hydrant](https://commons.wikimedia.org/wiki/File:Auxiliary_Water_Supply_System_fire_hydrant.JPG)
  guided the rounded meter housing and contrasting cap on a white hydrant.

## Tests

With the test targets built, run the local and shared regressions together.

```sh
ctest --test-dir .build/release --output-on-failure -R '^(bay_mobility|pedestrians|street_life)$'
```

[The Bay test](../tests/bay_mobility_tests.cpp) exercises a split one-way loop
through repeated signal changes, then checks real views for placement, deterministic
camera jumps, weather variation, mesh budgets and clearance.
