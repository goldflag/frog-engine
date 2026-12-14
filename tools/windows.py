#!/usr/bin/env python3
"""Cross-build and package the Windows x64 viewer from macOS."""

import argparse
import hashlib
import os
import re
import shutil
import subprocess
import tempfile
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile

from runtime_files import stage_runtime

ROOT = Path(__file__).resolve().parents[1]
WORK = ROOT / ".build/windows"
RELEASE = WORK / "release"
SDK = ROOT / ".build/sdk/macOS"
OUT = ROOT / "build/Windows-x64"
LLVM = WORK / "llvm-mingw-20261202-ucrt-macos-universal"
SDL = WORK / "SDL3-3.4.22"
TRIPLE = "x86_64-w64-mingw32"
SDL_WIN = SDL / TRIPLE
MARKER = "frog-development-package"


def run(*args, **kwargs):
    return subprocess.run(args, check=True, **kwargs)


def fetch(url, checksum):
    path = WORK / "downloads" / url.split("/")[-1]
    path.parent.mkdir(parents=True, exist_ok=True)
    source = path if path.exists() else path.with_suffix(".part")
    if source != path:
        print(f"Downloading {path.name}", flush=True)
        run("curl", "-fsSL", "--retry", "2", "--max-time", "300", url, "-o", source)
    with source.open("rb") as file:
        digest = hashlib.sha256()
        for block in iter(lambda: file.read(1024 * 1024), b""):
            digest.update(block)
    if digest.hexdigest() != checksum:
        raise SystemExit(f"SHA-256 mismatch for {source}. Remove the damaged download and retry.")
    if source != path:
        source.replace(path)
    return path


def unpack(path, url, checksum):
    if not path.is_dir():
        archive = fetch(url, checksum)
        with tempfile.TemporaryDirectory(dir=WORK) as temp:
            run("tar", "-xf", archive, "-C", temp)
            (Path(temp) / path.name).rename(path)


def prepare_llvm():
    unpack(
        LLVM,
        "https://github.com/mstorsjo/llvm-mingw/releases/download/20261202/"
        "llvm-mingw-20261202-ucrt-macos-universal.tar.xz",
        "cbf33e0d169989c45f250c01e22f6db85471def1c53474a9b408419de2f2e4fa",
    )


def prepare():
    if not (SDK / "bin/glslc").is_file():
        raise SystemExit("Run tools/sdk-mac.sh to prepare the Vulkan SDK first.")
    prepare_llvm()
    unpack(
        SDL,
        "https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/"
        "SDL3-devel-3.4.22-mingw.tar.gz",
        "ae41d22d9ce52214e9d691415caaa1205d9e3eedd0a903a87b0202dba73975c0",
    )
    # Use Khronos's Windows export list with the Mac SDK's portable headers.
    # Vulkan itself is provided by the player's graphics driver.
    exports = fetch(
        "https://raw.githubusercontent.com/KhronosGroup/Vulkan-Loader/v1.4.363/loader/vulkan-1.def",
        "9ba339b7f5ee2df28487698a6840ecf095fac58b415c2c89ad9f161e9d316378",
    )
    lib = WORK / "libvulkan-1.dll.a"
    if not lib.exists() or exports.stat().st_mtime > lib.stat().st_mtime:
        temp = lib.with_suffix(".tmp")
        run(LLVM / f"bin/{TRIPLE}-dlltool", "-d", exports, "-l", temp)
        temp.replace(lib)
    return lib


def build():
    lib = prepare()
    env = os.environ.copy()
    env.pop("VULKAN_SDK", None)
    run(
        "cmake",
        "-S",
        ROOT,
        "-B",
        RELEASE,
        "-G",
        "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={ROOT}/cmake/windows-llvm-mingw.cmake",
        f"-DFROG_LLVM_MINGW={LLVM}",
        f"-DVulkan_GLSLC_EXECUTABLE={SDK}/bin/glslc",
        f"-DVulkan_INCLUDE_DIR={SDK}/include",
        f"-DVulkan_LIBRARY={lib}",
        f"-DSDL3_DIR={SDL_WIN}/lib/cmake/SDL3",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_TESTING=OFF",
        "-DCMAKE_DISABLE_PRECOMPILE_HEADERS=ON",
        env=env,
    )
    run("cmake", "--build", RELEASE, "--target", "frog", env=env)


def audit(exe, dll):
    def read(path, flag):
        text = run(LLVM / "bin/llvm-readobj", flag, path, capture_output=True, text=True).stdout
        if "Format: COFF-x86-64" not in text:
            raise SystemExit(f"Expected a Windows x64 image at {path}")
        return text

    imports = read(exe, "--coff-imports")
    libraries = {n.lower() for n in re.findall(r"  Name: (\S+)", imports)}
    expected = {"sdl3.dll", "vulkan-1.dll", "kernel32.dll"}
    extra = {
        n
        for n in libraries - expected - {"winhttp.dll", "shell32.dll", "ole32.dll", "advapi32.dll"}
        if not n.startswith("api-ms-win-crt-")
    }
    if extra or expected - libraries:
        raise SystemExit(
            f"Review Windows DLL dependencies. Extra {extra}, missing {expected - libraries}"
        )
    exports = set(re.findall(r"  Name: (SDL_\w+)", read(dll, "--coff-exports")))
    symbols = set(re.findall(r"  Symbol: (SDL_\w+)", imports))
    if not symbols or symbols - exports:
        raise SystemExit(f"Mismatched SDL3.dll, unresolved symbols {symbols - exports}")
    print(f"Windows x64 imports verified, including {len(symbols)} SDL symbols.")


def package(make_zip):
    OUT.parent.mkdir(exist_ok=True)
    if OUT.is_symlink() or (OUT.exists() and not (OUT / MARKER).is_file()):
        raise SystemExit(f"Refusing to replace unrelated directory {OUT}")
    with tempfile.TemporaryDirectory(dir=OUT.parent, prefix=".frog-windows-") as stage:
        dest = Path(stage) / OUT.name
        stage_runtime(RELEASE, dest)
        (dest / MARKER).touch()
        run(LLVM / "bin/llvm-strip", "-o", dest / "frog.exe", RELEASE / "frog.exe")
        shutil.copy2(SDL_WIN / "bin/SDL3.dll", dest)
        diagnostics = (ROOT / "tools/windows-diagnostics.cmd").read_text()
        (dest / "Run diagnostics.cmd").write_bytes(diagnostics.replace("\n", "\r\n").encode("ascii"))
        shutil.copy2(ROOT / "tools/desktop-quickstart.txt", dest / "README.txt")
        audit(dest / "frog.exe", dest / "SDL3.dll")
        for shader in (dest / "shaders").glob("*.spv"):
            run(SDK / "bin/spirv-val", "--target-env", "vulkan1.3", shader)
        credits = dest / "Credits"
        shutil.copy2(SDL / "LICENSE.txt", credits / "SDL3.txt")
        shutil.copy2(LLVM / "LICENSE.TXT", credits / "LLVM.txt")
        shutil.copy2(SDK.parent / "Licenses/LICENSE.txt", credits / "Vulkan-SDK.txt")
        if make_zip:
            archive = Path(stage) / (OUT.name + ".zip")
            with ZipFile(archive, "w", compression=ZIP_DEFLATED, compresslevel=1) as bundle:
                for file in sorted(dest.rglob("*")):
                    if file.is_file():
                        bundle.write(file, file.relative_to(stage))
            archive.replace(OUT.with_suffix(".zip"))
        # Keep local screenshots out of distributable archives and across rebuilds.
        for output in ["captures", "Diagnostics"]:
            if (OUT / output).is_dir():
                shutil.copytree(OUT / output, dest / output, symlinks=True)
        previous = Path(stage) / "previous"
        if OUT.exists():
            OUT.rename(previous)
        try:
            dest.rename(OUT)
        except OSError:
            if previous.exists():
                previous.rename(OUT)
            raise
    print(f"Packaged {OUT}")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    flags = parser.add_mutually_exclusive_group()
    flags.add_argument("--build-only", action="store_true", help="Skip copying data and shaders")
    flags.add_argument("--zip", action="store_true", help="Also create build/Windows-x64.zip")
    args = parser.parse_args()
    build()
    if args.build_only:
        audit(RELEASE / "frog.exe", SDL_WIN / "bin/SDL3.dll")
    else:
        package(args.zip)
