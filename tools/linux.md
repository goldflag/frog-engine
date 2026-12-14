# Check the Linux build from macOS

Run this from the checkout root with Python 3, CMake 3.24+, Ninja and the
[local Vulkan SDK](sdk-mac.sh) prepared.

```sh
python3 tools/linux.py
```

The script reuses the pinned Clang and LLD binaries from [the Windows
build](windows.py), downloading them into `.build/windows` if necessary.
It verifies and unpacks about 16 MiB of [Debian snapshot](https://snapshot.debian.org/)
packages under `.build/linux`. No system installation, Docker or VM is required.
Subsequent builds reuse the compiler, sysroot and Ninja outputs.

CMake builds the x86-64 viewer and test executables. The script checks their
ELF interpreter, direct library imports and runtime paths, reports the highest
glibc and libstdc++ symbol versions used, and validates the shaders for Vulkan
1.3. SDL's configuration may mention missing ALSA and X11 development headers
during static library discovery. The viewer links the shared SDL library.

## Run on a Linux machine

Run `python3 tools/linux.py --tar` to package the executable, prepared data,
shaders and source credits into `build/Linux-x64.tar.gz`. Extract it and run
`./Linux-x64/run.sh`. The launcher resolves the data paths. The package
uses the target machine's SDL, curl, Vulkan loader and GPU driver.

The cross-build checks compilation and linkage only. To test without an archive,
copy `.build/linux/release/frog`, its sibling `shaders/` directory and the
checkout's prepared `data/` directory into a single folder. Run from that
folder so both relative paths resolve.

```sh
./frog --offline --view 5 --still globe.png
./frog --offline --view 0 --time 29
./frog --offline --view 0 --time 105 --bench 900 --trace bridge.csv
```

Use an x86-64 Linux system with a Vulkan 1.3 driver and loader, BC5/BC7 textures and an 8192-pixel image limit or higher, SDL 3.4+,
libcurl with the OpenSSL ABI (`libcurl.so.4`), glibc and libstdc++. The viewer imports
symbols through `GLIBC_2.35` and `GLIBCXX_3.4.30`. Installed libraries may have
higher requirements. Use the target distribution's runtime libraries. The
sysroot supplies Debian 12 development files plus newer SDL 3.4 headers and
a link-time library from Debian unstable. Its SDL binary requires newer
glibc and should stay in the build directory.
