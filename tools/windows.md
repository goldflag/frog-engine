# Windows x64 from a Mac

Run `python3 tools/windows.py --zip` from the checkout root. This creates a portable directory at `build/Windows-x64` and the matching `build/Windows-x64.zip`. Extract the whole archive on a Windows 10 or 11 x64 machine with a Vulkan 1.3 graphics driver. Start `frog.exe` in the extracted folder.

Use `python3 tools/windows.py` to update just the folder, or `python3 tools/windows.py --build-only` to compile and audit the executable without copying textures. Each packaging run replaces the generated directory. Keep custom files outside it. The `captures` and `Diagnostics` folders are preserved locally and excluded from new archives.

## Build inputs

Follow the [Mac setup](../README.md) to prepare CMake, Ninja and the local Vulkan SDK. The packaging step needs the generated terrain data. The first run downloads about 125 MiB of additional build inputs into `.build/windows` and verifies SHA-256 checksums.

- [LLVM-MinGW 20261202](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261202) provides Clang, LLD and the Windows UCRT toolchain. The executable statically links the LLVM C++ runtime.
- [SDL3 3.4.22](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22) supplies the MinGW import library, headers and x64 DLL.
- The Mac Vulkan SDK provides portable headers, `glslc` and `spirv-val`. The Windows Vulkan import library is built locally from the [Khronos loader export list](https://github.com/KhronosGroup/Vulkan-Loader/blob/v1.4.363/loader/vulkan-1.def). The graphics driver provides `vulkan-1.dll`.

The build audits the x64 machine type, DLL dependencies and imported SDL symbols. Packaging also validates SPIR-V for Vulkan 1.3.

## Windows smoke test

Double-click **Run diagnostics.cmd**. It renders Earth, the Eiger, Italy, Mount Fuji, downtown San Francisco and the Golden Gate, measures the downtown, Alpine descent and Milan routes offscreen at 1080p, then opens a 600-frame window over the bridge. Each run writes six images and a log to its own subfolder in `Diagnostics`. It uses only local data and sends no results anywhere.

For individual checks, use PowerShell from the extracted folder.

```powershell
.\frog.exe --offline --view 0 --time 105 --size 1440x900 --frames 600
.\frog.exe --view 4 --clean --size 1920x1080 --still captures/sunset.png
.\frog.exe --view 0 --clean --size 1920x1080 --bench 14760 --trace Diagnostics/flight.csv
```

Check the reported GPU, driver and target size and inspect the saved image. For a Vulkan validation pass on a development PC, install the Vulkan SDK and add `--validation` to the first command. Cross-compilation and import checks alone cannot establish driver support or frame rate.
