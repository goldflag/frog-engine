# Airport surfaces and lighting

Use the two cameras below to compare the runway environment by day and in rain at night. They point toward San Francisco and Tokyo Haneda. Both airports have a second layer of [terminal models, towers and parked aircraft](airside.md).

```sh
./run.sh --offline --at 37.611560 -122.352444 46 297.902 -3.3 --fov 42 --hour 14.1 --weather clear
./run.sh --offline --at 35.534163 139.809058 62 330.016 -3.2 --fov 33 --hour 21.5 --weather rain
```

## Rebuilding the data

[OurAirports](https://ourairports.com/data/) publishes public domain [airport and runway records](https://ourairports.com/help/data-dictionary.html). The [converter](runways.py) pins a [revision](https://github.com/davidmegginson/ourairports-data/tree/085194b3e688c3456ef8d2322f89f0d9b99fafbf) and checks the SHA-256 of both CSV files. The prepared snapshot includes 11,313 open paved strips. Of these, 8,500 report lighting.

```sh
python3 tools/runways.py
python3 tools/runways.py --verify
uv run tools/city_starter.py ksfo
uv run tools/city_starter.py rjtt
```

`--offline` on the converter reuses the two source files in `.build/airports`. The last two commands prepare local image, height and vector pages for the sample cameras. The [viewer](../README.md) can also stream these pages.

The converter filters incomplete records, unsupported surfaces, invalid designators and inconsistent lengths or grades. The `FRA1` pack stores the ends, width, elevations, designators, displaced thresholds, material and lighting flags. [The CPU sampler](../src/airfields.cpp) and [terrain shader](../shaders/airfields.glsl) grade the strip between its two elevations. The renderer bins up to 32 nearby strips into a 16 × 16 grid. Where strips cross, their grades blend. A narrow verge meets the surrounding relief. The grade fades back to the terrain at distance. Without the pack, the terrain and streamed map remain available.

## Visual interpretation

[Surface markings](../shaders/runway_surface.glsl) follow the stored designators and threshold displacements. Distance filtering preserves long thin paint strokes in oblique views. The pavement darkens when wet. [Light fixtures](../shaders/runway_lights.glsl) represent edge, threshold and end lights, with additional approach, centreline and touchdown lights on large scheduled-service strips. Direction affects the colour seen by the camera. Mapped taxiway lines supply the paths for green and blue fixtures in detailed areas.

The [FAA lighting diagrams in chapter 2](https://www.faa.gov/Air_Traffic/publications/media/AIM_Basic_w_Chg_1_dtd_8-7-25.pdf#page=100) informed the appearance. Paint, wear, fixture locations, colours and brightness are procedural. The source gives no complete lighting plan, pavement profile or current operating status. Use these scenes for visual simulation only. They are unsuitable for navigation, planning or training.
