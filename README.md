# Frog Engine

Fly through the Bernese Alps, orbit a peak and export repeatable shots with the same C++20 and Vulkan 1.3 renderer. Checkpoint 1 runs offline once its two terrain layers have been prepared.

**On the prepared Mac**, double-click `build/Frog Engine.app` or run `./run.sh` from this directory. The camera starts over Grindelwald looking toward the Eiger. Try double-clicking the rock face, dragging to rotate around it and scrolling closer. Press **W** to take over the camera or **4** to fly into the sunset.

## Controls

| Input | Effect |
|---|---|
| 1 / 2 / 3 / 4 | Start the Eiger, Aletsch Glacier, stratosphere or sunset route |
| Space | Pause the route or return to its current position |
| Drag, W/S, A/D, Q/E | Look around, move forward/back, strafe, descend/climb |
| Scroll, Shift | Set free-flight speed, hold for 6× boost |
| Double-click terrain | Orbit the selected point. Drag to rotate and scroll to change distance |
| O | Enter orbit at screen centre or leave orbit. Movement keys also release the target |
| + / − | Narrow or widen the vertical field of view |
| [ / ], T | Step local solar time by 15 minutes, toggle a daylight cycle |
| L | Cycle through terrain detail levels in colour, untextured relief and imagery |
| H, Tab | Show controls, toggle instruments |
| F12 | Save a PNG in `~/Pictures/Frog Engine` in the Mac app or `captures/` during development |
| Esc | Quit |

## Build from a clean checkout

Use a C++20 compiler, CMake 3.24+, Ninja, SDL 3.4+, Vulkan 1.3 with `glslc`, curl and [uv](https://docs.astral.sh/uv/). Terrain files, the SDK and packaged builds are local outputs excluded from Git.

### Apple Silicon

This path has been exercised on macOS 26 using KosmicKrisp. With Xcode command line tools and Homebrew available, run the following from the checkout root. The SDK script downloads a pinned [LunarG SDK](https://vulkan.lunarg.com/doc/view/latest/mac/getting_started.html), checks its SHA-256 and runs the installer with `--accept-licenses` into `.build/sdk`. It requires no sudo. Review the terms before using it.

```sh
brew install cmake ninja sdl3 uv
tools/sdk-mac.sh
uv run tools/alps.py
uv run tools/swiss.py
./run.sh
```

The [base terrain](tools/alps.md) is required. The [Swiss inset](tools/swiss.md) is optional and adds considerable detail near the Eiger and glacier. Both converters cache downloads under `.build/` and accept `--verify` and `--offline`.

`./run.sh` configures Ninja on its first run and builds changed sources and shaders thereafter. The default uses precompiled headers for incremental builds. Set `-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON` when configuring to keep the build directory small. In a running development build, use `cmake --build .build/release --target shaders` followed by **F5** to reload SPIR-V. Make a self-contained, ad-hoc signed development app with `./run.sh --help && tools/bundle-mac.sh`. The bundle includes a snapshot of the data and shaders. Repackage after changes.

### Windows and Linux

The same executable targets desktop Vulkan with dynamic rendering. These builds still need hardware testing. Use a Vulkan SDK, SDL3 with its CMake package, a Ninja-compatible compiler environment and a current GPU driver. Prepare the data with the two uv commands above. Make sure SDL3 is on the runtime library path.

```sh
cmake -S . -B .build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build .build/release
.build/release/frog --view 2
```

On Windows the executable is `.build/release/frog.exe`. Set `CMAKE_PREFIX_PATH` to your SDL3 installation if CMake cannot find it.

## Capture and measure

```sh
./run.sh --view 1 --orbit --retina
./run.sh --view 4 --time 3 --clean --size 2560x1440 --still captures/sunset.png
./run.sh --at 46.64893 7.98104 3550 167 -4 --hour 17 --fov 55
./run.sh --view 2 --clean --sequence captures/glacier --frames 120 --hz 60
./run.sh --view 1 --size 1440x900 --frames 600
./run.sh --view 3 --size 1920x1080 --bench 500 --clean
```

- `--at` takes latitude, longitude, altitude in metres above sea level, clockwise heading from north and pitch up in degrees. `--time` sets the route clock in seconds. Each route loops every 180 seconds. `--hour` sets midsummer solar time between 5 and 19.
- `--still` and `--sequence` render offscreen. Sequence frame zero starts at the requested time. `--clean` hides instruments and keeps image credits. With FFmpeg and libx264 available, `tools/flyover.sh` renders a 20-second 1080p60 MP4 of all four routes to `build/Alpine flight.mp4`.
- Window FPS measures frames submitted for presentation. The default enables vertical sync. Try `--no-vsync` to request an alternative presentation mode. `--retina` requests a high-density drawable. Check the actual target dimensions printed at launch.
- `--bench` runs a fixed 60 Hz camera path offscreen after 24 warm-up frames. CPU time excludes fence and swapchain acquisition waits. GPU timestamps cover rendering on supported devices. TRI counts submitted terrain triangles. MEM counts engine-owned Vulkan allocations and excludes swapchain images, driver overhead and host terrain copies.

## Validation

```sh
source tools/vulkan-env.sh
cmake --build .build/release
ctest --test-dir .build/release --output-on-failure
python3 tests/render.py --validation
```

The C++ tests cover chart coordinates, elevation interpolation, orbit picking, camera clearance, reversed depth, ring alignment and the four routes. The Python test runs the real renderer, compares nine culled views with complete meshes and checks fixed-step captures and the optional inset. Omit `--validation` if the Vulkan validation layer is unavailable. Use `--no-cull` to disable CPU patch rejection and `--no-detail` to test the base map.

## Scope and next steps

The current region covers 128 × 128 km centred on 46.55° N, 8° E. Its base grid is 31.25 m, with a 24.576 km square inset sampled at 6 m. Flight stays within 48 km of the centre on each horizontal axis and below 36 km altitude. The outer chart fades into an atmospheric horizon. A local equirectangular projection and curvature approximation are suitable for this region. Photographs retain baked shadows, and lighting and cloud cover are approximations.

[World and camera code](src/world.cpp) uses doubles on the CPU. [Terrain vertices](shaders/terrain.vert) sample elevation on up to nine nested grid levels and morph onto coarser grids. [The Vulkan backend](src/gpu.cpp) submits the visible terrain patches in one indexed draw, fills uncovered sky pixels and composites the [instruments](src/hud.cpp). SDL3 handles the window, input and PNG output.

The next scaling problem is replacing the two resident maps with streamed tiles and globe coordinates. Keep free flight, orbit and fixed-step capture as clients of the same world. Aircraft dynamics, individual buildings, ground-level materials, calibrated sensors and full-planet coverage are future work.

## Credits

See [Copernicus GLO-30 and EOxCloudless 2016](tools/alps.md#source-credits) and [SWISSIMAGE and swissALTI3D via Mapterhorn](tools/swiss.md#data-credits) for data sources, transformations and notices. Retain the imagery attribution on exports. [Inter](data/hud-Inter-OFL.txt) supplies the HUD glyphs. Rebuild the atlas with `uv run tools/hud-atlas.py`. The engine code is [MIT licensed](LICENSE).
