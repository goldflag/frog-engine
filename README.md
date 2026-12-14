# Frog Engine

Fly from the Pacific into downtown San Francisco, between the towers of the Golden Gate Bridge and back past Alcatraz. Press **5** to explore Earth at any time. Checkpoint 3 uses C++20, SDL3 and Vulkan 1.3. The globe, free camera, object orbits, guided flights and offscreen captures share one world.

## Start here

- **Mac** — Double-click `build/Frog Engine.app` or run `./run.sh` in a prepared checkout.
- **Windows x64** — Extract the whole `Windows-x64.zip` folder and start `frog.exe`. The machine needs a Vulkan 1.3 driver. Double-click `Run diagnostics.cmd` for local captures and timing logs.
- **Linux x64** — Extract `Linux-x64.tar.gz` and run `./Linux-x64/run.sh`. Install the [runtime dependencies](tools/linux.md#run-on-a-linux-machine) on the target machine.

In a prepared checkout, start the Bay flight offline or jump straight into the city.

```sh
./run.sh --offline
./run.sh --offline --view 0 --time 29
```

Use **Left** and **Right** to step through the Bay chapters. Press **Space** to pause. Double-click a tower or bridge while flying to orbit the point you picked. Drag to rotate and scroll to zoom. The display shows the name and altitude of the selected structure. Press **O** to release it. The camera can pass through objects in free flight.

| Start time | View 0 |
|---:|---|
| 0 s | Pacific descent |
| 20 s | South of Market |
| 29 s | Fremont Street and Salesforce Tower |
| 47 s | Transamerica Pyramid and Telegraph Hill |
| 68 s | Fisherman's Wharf and the Presidio |
| 105 s | Golden Gate Bridge |
| 135 s | Marin Headlands |
| 159 s | Bridge and skyline from the Pacific |
| 197 s | Alcatraz Island |
| 222 s | Return along the Embarcadero |
| 246 s | Continuous downtown orbit |

`./run.sh --chapters` lists every jump point. With FFmpeg installed, `python3 tools/planet-tour.py --bay` records the route and the first 12 seconds of the orbit as a chaptered 1080p60 film in `build/San Francisco.mp4`. Use `--highlights` for a 48-second edit including a night flight.

Try **6** for the 32-second descent, **7** to follow the lakes into Milan and **9** for a circuit of Mount Fuji. Press **5** to return to space. Drag to move the globe and zoom with the wheel or trackpad. Right-drag to tilt into an orbit, then press **G** to look straight down again.

Press **F** to find a city or paste coordinates such as `35.361, 138.727`. Use the arrows to choose a result. Press **Enter** to fly there in daylight or **Shift+Enter** to keep the sun fixed. Try `London, Canada` to narrow a search by country. The [local index](tools/places.md) covers 7,342 cities and towns and 18 built-in destinations including `Coit Tower`, `Golden Gate Bridge` and `181 Fremont`.

Interactive sessions request visible imagery and elevation tiles from EOX and AWS over HTTPS. The providers receive tile coordinates. Search text stays on the device. Use `./run.sh --offline` or `frog.exe --offline` for a completely local session. The packaged globe, Bay scene, Alpine layers, forests, 669 starter tiles and previously cached tiles remain available. An offline search with no nearby detail stops at a regional scale.

## Controls

| Input | Effect |
|---|---|
| 0, Left, Right | Start the Bay flight, previous chapter, next chapter |
| 1 / 2 / 3 / 4 | Eiger, Aletsch Glacier, stratosphere, Alpine sunset |
| 5 / 6 / 7 | Interactive globe, orbit to Eiger, Switzerland to Milan |
| 8 / 9 | Europe at night, Mount Fuji |
| Space | Pause or resume the active route. From view 5, start the descent |
| Drag, wheel or pinch | Move the globe and zoom around the cursor |
| Double-click on the globe | Centre the chosen point and move closer |
| Right drag or Ctrl+drag on the globe | Tilt into orbit. Drag to rotate, scroll to change distance |
| G / O | Look down from the current position, toggle orbit around the centre of the view |
| Double-click while flying | Orbit the selected building, bridge or terrain point |
| W / S, A / D, Q / E | Take over the camera. Move forward/back, sideways, down/up |
| Drag and scroll in free flight | Look around and change speed. Hold Shift for 6× boost |
| F | Find a place. Click or press Enter to fly. Esc closes the panel |
| + / − | Narrow or widen the vertical field of view |
| [ / ], T | Move the sun by 15 minutes, toggle the day cycle |
| C / L | Toggle clouds, cycle through mesh levels, bare relief, tile levels and normal imagery |
| H / Tab | Toggle controls, toggle instruments |
| F12 | Save a PNG in `~/Pictures/Frog Engine` in the Mac app or `captures/` in other builds |
| F5 / Esc | Reload compiled shaders, quit |

## Build from source

Use a C++20 compiler, CMake 3.24+, Ninja, SDL 3.4+, a Vulkan 1.3 SDK with `glslc`, Python 3, curl and [uv](https://docs.astral.sh/uv/). The viewer uses WinHTTP on Windows and libcurl 7.66+ on macOS and Linux. Generated data, SDKs and packages stay out of Git.

### Apple Silicon

With Xcode command line tools and Homebrew installed, run these commands from the checkout root. The SDK script checks a pinned LunarG download and runs its installer with `--accept-licenses` inside `.build/sdk`. Review the SDK terms before running it. The local build and app use KosmicKrisp for Vulkan on Metal.

```sh
brew install cmake ninja sdl3 uv
tools/sdk-mac.sh
uv run tools/planet.py
python3 tools/places.py
./run.sh
```

Only the [global maps](tools/planet.md) and the tracked HUD atlas are required for the globe. Without the Bay terrain the viewer starts in view 5. To match the packaged flights, prepare these layers in order. The tools cache large downloads under `.build/`. The Bay layer needs its baked textures, so finish the bake before starting the city. Use `--no-city` during a partial bake.

```sh
uv run tools/alps.py
uv run tools/swiss.py
uv run tools/starter.py
uv run tools/bay_surface.py
uv run tools/city_buildings.py
for region in bay swiss fuji; do
    uv run tools/landcover.py --chart "$region"
done
uv run tools/foliage.py
uv run tools/bay_pack.py
uv run tools/bay_detail.py
uv run tools/texture_pack.py
./run.sh --view 0 --offline
```

The [Alpine chart](tools/alps.md) covers 128 km square at 31.25 m per texel. The [Swiss inset](tools/swiss.md) adds 6 m sampling over 24.576 km square. The [starter set](tools/starter.md) adds 72.6 MiB of compressed image and height pairs around the Bay, Bernese Alps, Lombardy and Fuji.

The [Bay chart](tools/bay_surface.md) covers 24.576 km square. Terrain spacing is 6 m. Aerial imagery uses a 3 m regional layer, 0.5 m downtown sampling and 64 optional high-resolution cells along the route. [Building footprints](tools/city_buildings.md) include estimated heights where survey values were missing. The [canopy tool](tools/landcover.md) can reuse a compatible local map cache via `--cache PATH`. All runtime data stays in `data/`.

`bay_detail.py` is optional. `texture_pack.py` is also optional for source builds. It converts the globe, Alpine charts and foliage to BC7 with prefiltered mip levels. Repack a layer after changing its raw copy. The packager chooses the newest version. The prepared desktop packages need BC5 and BC7, 8,192-pixel textures, Vulkan 1.3 dynamic rendering, fragment demote and a graphics queue that supports compute. Budget at least 2 GiB for graphics at 1440 × 900 with the full scene. The Mac app uses the Vulkan driver supplied by the local SDK.

`./run.sh` incrementally builds the executable and shaders. During a session, run `cmake --build .build/release --target shaders` and press **F5**. Set `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` when configuring a smaller build directory.

### Desktop packages from the Mac

```sh
./run.sh --help
tools/bundle-mac.sh
python3 tools/windows.py --zip
python3 tools/linux.py --tar
```

The Mac app is ad-hoc signed for local development. The [Windows](tools/windows.md) and [Linux](tools/linux.md) helpers cache pinned cross-compilers and headers under `.build`, audit binary imports and validate SPIR-V. Each package takes a snapshot of the generated data and shaders. Rerun the corresponding helper after changes. Hardware and driver checks must run on the target platform.

For native desktop builds use a Vulkan SDK and SDL3 with its CMake package. On Linux install the libcurl development package. Set `CMAKE_PREFIX_PATH` if SDL3 is outside the default search paths. On Windows put `SDL3.dll` beside `frog.exe` or on the runtime path.

```sh
cmake -S . -B .build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build .build/release
.build/release/frog --view 5
```

## Capture and measure

```sh
./run.sh --view 0 --time 105 --size 1440x900 --frames 1200 --offline
./run.sh --view 0 --time 34 --clean --size 2560x1440 --still captures/fremont.png
./run.sh --view 0 --bench 14760 --clean --trace .build/bay.csv
./run.sh --at 37.795 -122.385 235 268 -12 --hour 20 --clean --still captures/night.png
./run.sh --at 37.7898 -122.395333 510 0 -90 --orbit --offline
./run.sh --view 6 --time 14 --size 1440x900 --frames 1200 --offline
./run.sh --view 7 --time 54 --clean --size 2560x1440 --still captures/italy.png
./run.sh --view 9 --clean --sequence captures/fuji --frames 120 --hz 60 --poses captures/fuji/cameras.csv
./run.sh --place "Tokyo" --stream --wait-tiles 30 --still captures/tokyo.png
./run.sh --at 35.262 138.742 7100 -7 -18 --hour 15.5 --fov 55
./run.sh --view 6 --size 1920x1080 --bench 1920 --clean
./run.sh --view 7 --size 1920x1080 --bench 5040 --clean
```

- `--at` takes decimal latitude, longitude, metres above sea level, clockwise heading from north and pitch up in degrees. `--hour` sets the starting local solar time from 0 to 24. `--time` sets the route clock in seconds. Views 1–4, 8 and 9 loop every 180 seconds. View 6 joins view 1. View 7 stops at 84 seconds.
- `--still`, `--sequence`, `--raw FILE.bgra` and `--bench` run offscreen. The camera advances by a fixed step for sequences. Frame zero starts at the requested time. `--clean` hides instruments and keeps credits. With FFmpeg and libx264 available, `python3 tools/planet-tour.py` renders `build/Planetary flight.mp4` at 1080p60. `tools/flyover.sh` renders the four original Alpine flights.
- Add `--poses FILE.csv` to a still, PNG sequence or raw recording to save one row per output frame. Each row records the scene clock, camera position, intrinsics, orientation, sun direction and exposure. Coordinates use the engine's 6,371,000 m spherical Earth. The X axis passes through latitude and longitude zero, Y through 90° east and Z through the North Pole. This is a simulation coordinate system with no survey calibration.
- For pixel `(i, j)` counted from the top left, the nominal ray starts at `eye` and points along `forward + right * ((i + 0.5 - cx) / fx) + down * ((j + 0.5 - cy) / fy)`. Normalize this direction before using distances in metres. Poses describe the central pinhole projection. Antialiasing uses subpixel samples and raw video can blend previous frames.
- Offscreen runs default to offline mode. The first capture waits up to two seconds for local tiles. Benchmarks start immediately. Use `--wait-tiles SEC` to change the first-frame limit. Subsequent frames continue to load asynchronously. Fix the data and cache contents for comparisons. Tile arrival order can affect intermediate frames.
- `--cache DIR` overrides the tile cache. Defaults are `~/Library/Caches/Frog Engine/tiles-v1` on Mac, `%LOCALAPPDATA%\Frog Engine\tiles-v1` on Windows and `$XDG_CACHE_HOME/frog-engine/tiles-v1` or `~/.cache/frog-engine/tiles-v1` on Linux. `--disk-mib 0` disables new writes. `--no-stream` disables all tile reads and requests. Use `--no-detail`, `--no-alps`, `--no-clouds` and `--no-cull` to isolate individual layers.
- `--no-city`, `--no-trees`, `--no-shadows` and `--no-traffic` isolate the Bay, vegetation, local shadow maps, and moving cars and boats. `--no-cull` disables terrain patch rejection. `--msaa 1|2|4|8` replaces the temporal path with conventional raster samples up to the chosen count and hardware limit.
- Window FPS measures submissions for presentation. VSync is on by default. `--no-vsync` requests an alternative present mode. `--retina` requests a high-density drawable. Check the actual size printed at launch.
- `--bench` uses a fixed 60 Hz camera path after 24 warm-up frames. CPU work excludes fence and swapchain acquisition waits. GPU time uses hardware timestamps when available. Use `--trace FILE.csv` with a benchmark for frame times, position, altitude and terrain uploads. Trace output is written after the measurement. GPU fields are empty when timestamps are unavailable. TRI includes submitted terrain and main-pass objects. MEM counts engine-owned Vulkan allocations, excluding swapchain images, host terrain copies and driver overhead.

### Inspect the Bay flight

After recording the chaptered movie with `python3 tools/planet-tour.py --bay`, run a separate benchmark with the same route and a 60 Hz camera clock. The final 12 seconds cover the downtown orbit. The [report generator](tools/flight_report.py) uses FFprobe and Python 3.

```sh
./run.sh --offline --view 0 --clean --size 1920x1080 --bench 15480 \
  --trace .build/flight.csv > .build/flight.log
python3 tools/flight_report.py .build/flight.csv .build/flight.log
```

Open `build/Bay performance.html` alongside `build/San Francisco.mp4` in a browser that supports H.264. The page works offline. Select a chapter to jump to its start, click the graph to inspect the slowest frame under the pointer, or focus it and use the arrow keys to step a frame at a time. Hold Shift to step five seconds. Each column shows median and peak GPU time for the frames it covers. Throughput excludes video encoding. The first timing sample is at 1/60 s. Seeking matches camera time across two runs, so a slow frame in the benchmark need not look different in the film.

### Checkpoint 3 measurements

These are single runs on an Apple M5 Pro with KosmicKrisp, the packaged data, offline tiles and default temporal antialiasing. Other graphics workloads were running. The GPU times include stalls and the averages can hide visible hitches.

| Run | Resolution | Frames | Frames/s | GPU median | GPU 99th percentile |
|---|---|---:|---:|---:|---:|
| Mac app window, from 28 s downtown | 1440 × 900 | 1,200 | 114.2 | 4.59 ms | 25.83 ms |
| Offscreen, descent through the waterfront | 1440 × 900 | 14,760 | 257.8 | 2.63 ms | 19.01 ms |
| Offscreen, including the downtown orbit | 1920 × 1080 | 15,480 | 244.4 | 3.29 ms | 19.74 ms |

In the 1080p run, 236 frames exceeded 16.67 ms on the GPU. The peak visible set included 139,461 building volumes. Vulkan allocations totalled 1,009 MiB. The renderer reported zero instance list overflows.

With the SDK and dependencies already installed, building the Release `frog` target and shaders in an empty Ninja build directory took 2.59 s after configuration. Recompiling `main.cpp` and linking took 0.65 s. The build directory used 26 MiB and the executable was 918 KiB. Disabling precompiled headers reduced that directory to 4.5 MiB and raised the clean build time to 3.93 s. These measurements exclude generated world data and the SDK.

## World and resource limits

[Geodesy](src/geodesy.cpp) uses double-precision Earth-centred coordinates on a sphere of radius 6,371 km. [Navigation](src/navigation.cpp) supports terrain picking, collision clearance, free movement and a north-up globe. The camera can reach 44,000 km above sea level. [Flight](src/flight.cpp) handles the routes and great-circle moves.

The [renderer](src/gpu.cpp) projects an analytical globe from space. Below 420 km, a camera-relative [terrain mesh](shaders/terrain.vert) blends into the globe with up to eleven nested levels, a reversed depth buffer and one indexed draw for visible patches. [Surface lighting](shaders/terrain.frag) combines imagery, elevation, slope shading and procedurally generated rock grain. The [atmosphere](shaders/atmosphere.glsl) includes a fixed June sun path, day and night, cloud cover and aerial perspective.

[Tile selection](src/tiles.cpp) uses screen footprint, altitude and view direction to request up to 112 Web Mercator tiles at zoom levels 6–13. Two [I/O workers](src/tile_io.cpp) prioritise disk hits and cancel stale requests. Up to 32 decoded or in-flight tiles use a queue with a 12 MiB decoded-pixel limit. The resident cache has 160 slots, 60 MiB each on CPU and GPU. The viewer uploads at most three pairs per frame. Missing or rejected tiles leave a coarser layer visible. The writable disk budget defaults to 1 GiB. See the [tile format and limits](tools/tiles.md).

### Bay geometry and vegetation

The reference bake contains 211,025 footprint volumes. The rendered district keeps 184,271 after clipping the border and substituting [landmarks](tools/landmarks.md). One building can have multiple volumes. [District construction](src/district.cpp) assigns each a stable local key and a procedural material recipe. In interactive mode the [picker](src/picking.cpp) intersects landmark triangles, building walls and roofs, then tests terrain occlusion. It omits rooftop machinery, moving vehicles and vegetation. `--orbit` prints the initial intersection and the local feature key when present.

Three charts hold 3,073,137 inferred [tree crowns](tools/landcover.md). The Transit Center roof garden adds 243 more. The whole regional data set fits in memory for this checkpoint. Per frame, [GPU culling](shaders/cull.comp) rejects groups, chooses a level of detail for visible objects and selects shadow casters. A [second compute pass](shaders/compact.comp) packs indices in a stable order for indirect instanced drawing. A finer view can reveal exact outlines, gables, equipment, mullions, blinds and reflections from the skyline. [Moving traffic](tools/traffic.md) and [watercraft](tools/watercraft.md) follow deterministic routes.

The default [temporal resolve](shaders/resolve.frag) reprojects history using camera-relative depth, rejects disocclusions and adds local contact shadows. Still images and independent PNG sequence frames resolve eight samples at the requested pose. Interactive and raw video frames reuse prior submissions. Local shadows use a 3,072-pixel map. Bay water samples a reflected scene at 896 × 512. Both use the current lighting.

### Limits

The world uses a spherical approximation. Polar areas above about 85° use the resident maps. Source dates and survey heights differ. Shadows in the photos, static cloud coverage and coarse coastlines can remain visible. Detail depends on the source resolution and network coverage. The viewer has camera flight and surface clearance. Buildings, street lighting, roads and animated traffic are regional. Elevation, footprints, canopy, photographs and water boundaries have different dates and resolutions. The camera paths are choreographed. Aircraft dynamics, worldwide city streaming, street-level ground truth, live weather and calibrated sensor outputs are future work.

## Validation

```sh
source tools/vulkan-env.sh
cmake --build .build/release
ctest --test-dir .build/release --output-on-failure
python3 tests/render.py --validation
cmake --build .build/release --target interaction_tests
.build/release/interaction_tests --validation
```

The C++ suites exercise world coordinates, navigation, search, tile I/O, residency, the district, object picking, bridge geometry, traffic, watercraft and route clearance. The Python test compares culled and complete terrain renders, toggles layers and checks PNG and raw captures. The optional interaction test needs a desktop session and a Vulkan driver. It drives the actual SDL event loop in a hidden window, checks controls, search and resizing and writes screenshots to `.build/interaction`. Omit `--validation` if the Vulkan validation layer is unavailable. The opt-in `.build/release/tile_io_tests --live` checks a real download, cache repair and offline replay.

## Credits

See the [Bay imagery and terrain](tools/bay_surface.md), [buildings](tools/city_buildings.md), [landmarks](tools/landmarks.md), [roads and trees](tools/landcover.md), [procedural foliage](tools/foliage.md), [global maps](tools/planet.md#sources-and-credits), [EOxCloudless and Copernicus](tools/alps.md#source-credits), [Swiss imagery and heights](tools/swiss.md#data-credits), [Mapzen and regional terrain providers](tools/tiles.md#credits) and [Natural Earth](tools/places.md#source) for data provenance and notices. Retain image credits on exports. The packages include a `Credits` directory. [Inter](data/hud-Inter-OFL.txt) supplies the HUD glyphs. Rebuild the atlas with `uv run tools/hud-atlas.py`. The engine code is [MIT licensed](LICENSE).
