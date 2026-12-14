# Pedestrians in streamed cities

[Pedestrians](../src/pedestrians.cpp) follows the same zoom-14 street endpoints and
widths as the [road surface](../shaders/city_surface.glsl). The layer runs with city
traffic. `--no-traffic` turns it off. It applies to streamed vector cities, excluding
the separate baked Bay chart.

## Walking routes

On first use the page indexes streets, building outlines and trees in local metres.
A nearby street gets a pair of sidewalk tracks where there is room, or a single
file beside narrower frontages. Mapped urban paths get a central track. Clearance
tests reject water, footprints, tree trunks, named landmark lots, other vehicle
lanes and conflicting corners. Major shopping areas in New York, London, Paris
and Tokyo receive extra foot traffic. Other streets use local building density.

Walkers on broad stretches follow loops with rounded ends. Gaps vary along the
loop, and some pairs walk abreast before falling back into single file at the
turn. On short or narrow stretches people wait, turn or retrace the same path.
The seed and simulation clock determine each pose, so seeking or changing the
render origin preserves the local crowd. A planted foot moves back at walking
speed in the body frame. A two-link leg solver bends the knee to reach it, with
separate heel and toe pivots and a swing phase. Nearby walkers sample the slope
of the terrain under their shoes.

## Rendering

[The mesh builder](../src/pedestrians.cpp) makes four outfits with three levels
of detail each, plus the corresponding umbrella variants. These share indexed
buffers and the [instance layout](../src/pedestrians.hpp). The nearest 224
candidates within 147 metres have priority, with a fade approaching the cutoff.
Up to 19 use the finest mesh and up to 78 use either of the nearer levels,
depending on projected size. The shadow pass takes the coarsest silhouette.
[Foot contact](../shaders/foot.vert) uses the same leg transforms to place two
fading sole shadows on the ground.

[Joint deformation](../shaders/pedestrian.vert) moves the arms, sleeves, bags,
head, shoes, coat hem and umbrella in one draw per visible outfit and level.
[Surface shading](../shaders/pedestrian.frag) adds face detail, hair, seams,
creases, rain sheen, street lighting and local shadows. Eight curved fabric
panels meet along raised umbrella ribs. Some umbrellas use temporally sampled
transmission to suggest clear vinyl. With direct MSAA they appear frosted.

## Comparing with photographs

These are visual references only. The game contains original procedural geometry
and shading. No photograph or likeness is embedded. Camera position, date,
weather and the number and identity of the people differ from each reference.

| Location | Reference and detail to compare |
| --- | --- |
| New York | Compare groups and gaps on [pedestrianized Broadway](https://commons.wikimedia.org/wiki/File:TSq_Bwy_pedestrianized_jeh.jpg) and the backpacks and layered clothing on [Eighth Avenue](https://commons.wikimedia.org/wiki/File:Pedestrians_Walking_South_on_Eighth_Avenue_Near_West_31st_Street,_New_York_City.jpg) by Wiki.cullin, CC0. |
| London | Compare the walking poses and occasional bright jacket in [Oxford Street Shoppers](https://commons.wikimedia.org/wiki/File:Oxford_Street_Shoppers.jpg) by Waterford_Man, CC BY 2.0, and dark silhouettes on [Regent Street in the rain](https://commons.wikimedia.org/wiki/File:Regent_Street_In_The_Rain.jpg). |
| Paris | Check the open space between groups and the kerb on [Boulevard Haussmann](https://commons.wikimedia.org/wiki/File:Boulevard_Haussmann,_Paris_8e_1.jpg) and [the corner at Rue de Rome](https://commons.wikimedia.org/wiki/File:Angle_Boulevard_Haussmann-Rue_de_Rome_%C3%A0_Paris_%28septembre_2023%29.jpg). |
| Tokyo | Compare the ribbed translucent canopies in [Rain at Shibuya](https://commons.wikimedia.org/wiki/File:Shibuya_-rainy_day.jpg) by ivva and [Shibuya crossing in the rain](https://commons.wikimedia.org/wiki/File:Shibuya_kruising_in_de_regen,_-30_april_2014_a.jpg) by Eddy Milfort, both CC BY-SA 2.0. For nighttime contrast see [Tokyo](https://commons.wikimedia.org/wiki/File:Tokyo_%2816230379595%29.jpg) by Moyan Brenn, CC BY 2.0. |

With the starter tiles installed, run from the repository root in a Vulkan
environment. Change `--time` to inspect different phases of a stride.

```sh
mkdir -p .build/people
pedestrian_still() {
    name=$1
    shift
    .build/release/frog --offline --clean --size 1440x900 --wait-tiles 10 \
        --still ".build/people/$name.png" --ground "$@"
}
pedestrian_still portrait 40.75810 -73.98550 1.58 2 -7 --fov 36 --hour 15 --time 2 --weather overcast
pedestrian_still regent 51.511532 -.139034 1.72 333 1 --fov 39 --hour 15 --time 7 --weather overcast
pedestrian_still paris 48.8731 2.33234 1.7 285 6 --time 0 --weather broken
pedestrian_still shibuya 35.65952 139.70044 1.67 312 0 --fov 46 --hour 13 --time 6.4 --weather rain
```

## Limits and checks

Crowds are illustrative. They do not reproduce observed individuals, live
footfall or traffic-signal behavior. People stay on their block and do not
cross vehicle lanes. Routes stop at tile edges. The source data groups some
pedestrian and cycle paths together. Clearances use sampled outlines and a
coarse water mask, so a small detail such as a projecting sign, bag or canopy
can still overlap. Close portraits show simplified anatomy and clothing.
Sole contact follows a local terrain tangent and can differ from a coarse
terrain triangle on a steep or uneven street.

The [test](../tests/pedestrian_tests.cpp) checks the meshes, deterministic
clock, planted feet, grade, clearance, rain response and draw limits on a
synthetic block. It also exercises each of the four real starter charts when
the corresponding tile is present.

```sh
cmake --build .build/release --target pedestrian_tests
ctest --test-dir .build/release -R '^pedestrians$' --output-on-failure
```
