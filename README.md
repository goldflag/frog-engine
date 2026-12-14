# Frog Engine

Explore Earth, descend from orbit into the Bernese Alps and fly into Italy in one continuous world. Checkpoint 2 uses C++20, SDL3 and Vulkan 1.3. The globe, free camera, terrain orbits, scripted flights and offscreen captures all use the same renderer.

## Start here

- **Mac** — Double-click `build/Frog Engine.app` or run `./run.sh` in a prepared checkout.
- **Windows x64** — Extract the whole `Windows-x64.zip` folder and start `frog.exe`. The machine needs a Vulkan 1.3 driver. Double-click `Run diagnostics.cmd` for local captures and timing logs.
- **Linux x64** — Extract `Linux-x64.tar.gz` and run `./Linux-x64/run.sh`. Install the [runtime dependencies](tools/linux.md#run-on-a-linux-machine) on the target machine.

Try **6** for the 32-second descent, **7** to follow the lakes into Milan and **9** for a circuit of Mount Fuji. Press **5** to return to space. Drag to move the globe and zoom with the wheel or trackpad. Right-drag to tilt into an orbit, then press **G** to look straight down again.

Press **F** to find a city or paste coordinates such as `35.361, 138.727`. Use the arrows to choose a result. Press **Enter** to fly there in daylight or **Shift+Enter** to keep the sun fixed. Try `London, Canada` to narrow a search by country. The [local index](tools/places.md) covers 7,342 cities and towns plus five featured landmarks.

Interactive sessions request visible imagery and elevation tiles from EOX and AWS over HTTPS. The providers receive tile coordinates. Search text stays on the device. Use `./run.sh --offline` or `frog.exe --offline` for a completely local session. The packaged globe, Swiss layers, 445 starter tiles and previously cached tiles remain available. An offline search with no nearby detail stops at a regional scale.

## Controls

| Input | Effect |
|---|---|
| 1 / 2 / 3 / 4 | Eiger, Aletsch Glacier, stratosphere, Alpine sunset |
| 5 / 6 / 7 | Interactive globe, orbit to Eiger, Switzerland to Milan |
| 8 / 9 | Europe at night, Mount Fuji |
| Space | Pause or resume the active route. From view 5, start the descent |
| Drag, wheel or pinch | Move the globe and zoom around the cursor |
| Double-click on the globe | Centre the chosen point and move closer |
| Right drag or Ctrl+drag on the globe | Tilt into orbit. Drag to rotate, scroll to change distance |
| G / O | Look down from the current position, toggle orbit around the terrain |
| Double-click while flying | Orbit the selected terrain point |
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

Only the [global maps](tools/planet.md) are required to launch. To match the packaged flights, also prepare the following optional layers. The terrain tools cache downloads and support `--verify`.

```sh
uv run tools/alps.py
uv run tools/swiss.py
uv run tools/starter.py
./run.sh --view 6 --offline
```

The [Alpine chart](tools/alps.md) covers 128 km square at 31.25 m per texel. The [Swiss inset](tools/swiss.md) adds 6 m sampling over 24.576 km square. The [starter set](tools/starter.md) adds about 49.6 MiB of compressed tiles for the descent, Lombardy and Fuji.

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
./run.sh --view 6 --time 14 --size 1440x900 --frames 1200 --offline
./run.sh --view 7 --time 54 --clean --size 2560x1440 --still captures/italy.png
./run.sh --view 9 --clean --sequence captures/fuji --frames 120 --hz 60
./run.sh --place "Tokyo" --stream --wait-tiles 30 --still captures/tokyo.png
./run.sh --at 35.262 138.742 7100 -7 -18 --hour 15.5 --fov 55
./run.sh --view 6 --size 1920x1080 --bench 1920 --clean
./run.sh --view 7 --size 1920x1080 --bench 5040 --clean
```

- `--at` takes decimal latitude, longitude, metres above sea level, clockwise heading from north and pitch up in degrees. `--hour` sets the starting local solar time from 0 to 24. `--time` sets the route clock in seconds. Views 1–4, 8 and 9 loop every 180 seconds. View 6 joins view 1. View 7 stops at 84 seconds.
- `--still`, `--sequence`, `--raw FILE.bgra` and `--bench` run offscreen. The camera advances by a fixed step for sequences. Frame zero starts at the requested time. `--clean` hides instruments and keeps credits. With FFmpeg and libx264 available, `python3 tools/planet-tour.py` renders `build/Planetary flight.mp4` at 1080p60. `tools/flyover.sh` renders the four original Alpine flights.
- Offscreen runs default to offline mode. The first capture waits up to two seconds for local tiles. Benchmarks start immediately. Use `--wait-tiles SEC` to change the first-frame limit. Subsequent frames continue to load asynchronously. Fix the data and cache contents for comparisons. Tile arrival order can affect intermediate frames.
- `--cache DIR` overrides the tile cache. Defaults are `~/Library/Caches/Frog Engine/tiles-v1` on Mac, `%LOCALAPPDATA%\Frog Engine\tiles-v1` on Windows and `$XDG_CACHE_HOME/frog-engine/tiles-v1` or `~/.cache/frog-engine/tiles-v1` on Linux. `--disk-mib 0` disables new writes. `--no-stream` disables all tile reads and requests. Use `--no-detail`, `--no-alps`, `--no-clouds` and `--no-cull` to isolate individual layers.
- Window FPS measures submissions for presentation. VSync is on by default. `--no-vsync` requests an alternative present mode. `--retina` requests a high-density drawable. Check the actual size printed at launch.
- `--bench` uses a fixed 60 Hz camera path after 24 warm-up frames. CPU work excludes fence and swapchain acquisition waits. GPU time uses hardware timestamps when available. TRI counts submitted terrain triangles. MEM counts engine-owned Vulkan allocations, excluding swapchain images, host terrain copies and driver overhead.

## World and resource limits

[Geodesy](src/geodesy.cpp) uses double-precision Earth-centred coordinates on a sphere of radius 6,371 km. [Navigation](src/navigation.cpp) supports terrain picking, collision clearance, free movement and a north-up globe. The camera can reach 44,000 km above sea level. [Flight](src/flight.cpp) handles the routes and great-circle moves.

The [renderer](src/gpu.cpp) projects an analytical globe from space. Below 420 km, a camera-relative [terrain mesh](shaders/terrain.vert) blends into the globe with up to eleven nested levels, a reversed depth buffer and one indexed draw for visible patches. [Surface lighting](shaders/terrain.frag) combines imagery, elevation, slope shading and procedurally generated rock grain. The [atmosphere](shaders/atmosphere.glsl) includes a fixed June sun path, day and night, cloud cover and aerial perspective.

[Tile selection](src/tiles.cpp) uses screen footprint, altitude and view direction to request up to 112 Web Mercator tiles at zoom levels 6–13. Two [I/O workers](src/tile_io.cpp) prioritise disk hits and cancel stale requests. Up to 32 decoded or in-flight tiles use a queue with a 12 MiB decoded-pixel limit. The resident cache has 160 slots, 60 MiB each on CPU and GPU. The viewer uploads at most three pairs per frame. Missing or rejected tiles leave a coarser layer visible. The writable disk budget defaults to 1 GiB. See the [tile format and limits](tools/tiles.md).

The world uses a spherical approximation. Polar areas above about 85° use the resident maps. Source dates and survey heights differ. Shadows in the photos, static cloud coverage and coarse coastlines can remain visible. Detail depends on the source resolution and network coverage. The viewer has camera flight and surface clearance. Aircraft dynamics, procedural buildings, street-scale materials, live weather and calibrated sensor outputs are future work.

## Validation

```sh
source tools/vulkan-env.sh
cmake --build .build/release
ctest --test-dir .build/release --output-on-failure
python3 tests/render.py --validation
cmake --build .build/release --target interaction_tests
.build/release/interaction_tests --validation
```

The five C++ suites exercise world coordinates and projection, camera controls and search, tile I/O, selection and residency under eviction. The Python test compares culled and complete terrain renders, toggles layers and checks PNG and raw captures. The optional interaction test needs a desktop session and a Vulkan driver. It drives the actual SDL event loop in a hidden window, checks controls, search and resizing and writes screenshots to `.build/interaction`. Omit `--validation` if the Vulkan validation layer is unavailable. The opt-in `.build/release/tile_io_tests --live` checks a real download, cache repair and offline replay.

## Credits

See the [global maps](tools/planet.md#sources-and-credits), [EOxCloudless and Copernicus](tools/alps.md#source-credits), [Swiss imagery and heights](tools/swiss.md#data-credits), [Mapzen and regional terrain providers](tools/tiles.md#credits) and [Natural Earth](tools/places.md#source) for data provenance and notices. Retain image credits on exports. The packages include a `Credits` directory. [Inter](data/hud-Inter-OFL.txt) supplies the HUD glyphs. Rebuild the atlas with `uv run tools/hud-atlas.py`. The engine code is [MIT licensed](LICENSE).
