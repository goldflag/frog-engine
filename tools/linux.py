#!/usr/bin/env python3
"""Cross-compile the viewer and its tests for Linux x86-64 on a Mac, then check the ELF and SPIR-V."""

import argparse
import hashlib
import os
import re
import shutil
import tarfile
import tempfile
from pathlib import Path

from runtime_files import stage_runtime
from windows import LLVM, ROOT, SDK, prepare_llvm, run

WORK = ROOT / ".build/linux"
RELEASE = WORK / "release"

# Debian 12 amd64 plus SDL 3.4 from unstable. We link against the SDL ABI only.
# None of these packages are installed, executed, or bundled with the viewer.
ARCHIVE = "https://snapshot.debian.org/archive/debian/20261213T000000Z/pool/main/"
PACKAGES = """\
3042904de01f9c4fbdcf1452b8f81abedcf2b015f9b9deba109063322b5bd68b c/curl/libcurl4_7.88.1-10+deb12u15_amd64.deb
dbd69b15ecb49331f53fbc3483b0508997e2fab551e48c53951391f254b73890 c/curl/libcurl4-openssl-dev_7.88.1-10+deb12u15_amd64.deb
d720259380a84f2ffc6fe516eff5cbe9c8a005138e8d6a5748747ba4b3404a82 g/gcc-12/libgcc-12-dev_12.2.0-14+deb12u1_amd64.deb
3016e62cb4b7cd8038822870601f5ed131befe942774d0f745622cc77d8a88f7 g/gcc-12/libgcc-s1_12.2.0-14+deb12u1_amd64.deb
d28def6c23630432b57cb38a4c2fd67a79d4e0484027386ca6e8d6005c3d7a73 g/gcc-12/libstdc++-12-dev_12.2.0-14+deb12u1_amd64.deb
5cd3171216d4ab0fc911cfe9c35509bf2dd8f47761c43b7f6a4296701551a24d g/gcc-12/libstdc++6_12.2.0-14+deb12u1_amd64.deb
ba4f88f73dbc3ae9055f3c20f4523bfdbaf1ad13ff95e258924f77d20b4fbedf g/glibc/libc6_2.36-9+deb12u14_amd64.deb
0218fc2befcd784c1b0c6292c0a137ce89fad054efaa579ad083bee0f2c01aae g/glibc/libc6-dev_2.36-9+deb12u14_amd64.deb
8bb258735b9dffbb111da778ebdd024750878e435ffd9dfcadcb6762ede6b4cf l/linux/linux-libc-dev_6.1.176-1_amd64.deb
1a3dcf32a47524edfe5eef97bfdb0766fe656f4ae6c5e999291c6a7eb2f07655 v/vulkan-loader/libvulkan-dev_1.3.239.0-1_amd64.deb
622f28b807ba55a1f5ad1622ff83aa2c5b11fedbec074850e04c10a8f28b43d3 v/vulkan-loader/libvulkan1_1.3.239.0-1_amd64.deb
a1518014f3a2cbc395ecde87b886e723556bc8c52fa3cc4fcc3d3e45479f27f0 libs/libsdl3/libsdl3-0_3.4.22+ds2-1_amd64.deb
e6384ea472ff31e825d1703b27e13321bdd863f6ea8f4e36d6020c81cd84df5f libs/libsdl3/libsdl3-dev_3.4.22+ds2-1_amd64.deb
"""


def sysroot():
    identity = hashlib.sha256(PACKAGES.encode()).hexdigest()[:12]
    root = WORK / f"sysroot-{identity}"
    if root.is_dir():
        return root
    downloads = WORK / "downloads"
    downloads.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=WORK) as temp:
        staging = Path(temp)
        for line in PACKAGES.splitlines():
            checksum, path = line.split()
            package = downloads / Path(path).name
            source = package if package.is_file() else staging / package.name
            if source != package:
                print(f"Fetching {package.name}", flush=True)
                run("curl", "-fsSL", "--retry", "2", "--max-time", "90", ARCHIVE + path, "-o", source)
            if hashlib.sha256(source.read_bytes()).hexdigest() != checksum:
                raise SystemExit(
                    f"SHA-256 mismatch for {package.name}. Remove any damaged download and retry."
                )
            if source != package:
                source.replace(package)
            # macOS bsdtar can read both the Debian ar container and its data archive.
            data = run("tar", "-xOf", package, "data.tar.xz", capture_output=True).stdout
            run("tar", "-xf", "-", "-C", staging, input=data)
        # Keep absolute links such as /lib64/ld-linux-x86-64.so.2 inside the sysroot.
        for link in staging.rglob("*"):
            if link.is_symlink():
                target = os.readlink(link)
                if target.startswith("/"):
                    link.unlink()
                    link.symlink_to(os.path.relpath(staging / target[1:], link.parent))
        staging.rename(root)
    return root


def audit(path):
    report = run(LLVM / "bin/llvm-readelf", "-hlVd", path, capture_output=True, text=True).stdout
    if not (
        re.search(r"Class:\s+ELF64", report)
        and re.search(r"Machine:.*X86-64", report)
        and "Requesting program interpreter: /lib64/ld-linux-x86-64.so.2" in report
    ):
        raise SystemExit(f"Expected a dynamically linked Linux x86-64 executable at {path}")
    if "(RUNPATH)" in report or "(RPATH)" in report or os.fsencode(ROOT) in path.read_bytes():
        raise SystemExit(f"Unexpected runtime search path or host directory in {path}")
    imports = set(re.findall(r"Shared library: \[(.*?)\]", report))
    runtime = {"libstdc++.so.6", "libgcc_s.so.1", "libc.so.6", "libm.so.6"}
    viewer = {"libSDL3.so.0", "libvulkan.so.1", "libcurl.so.4"}
    extra = imports - runtime - viewer
    missing = viewer - imports if path.name == "frog" else set()
    if extra or missing:
        raise SystemExit(f"{path.name} unexpected imports {sorted(extra)}, missing {sorted(missing)}")
    versions = []
    for abi in ("GLIBC", "GLIBCXX"):
        numbers = re.findall(rf"Name: {abi}_([0-9.]+)", report)
        if numbers:
            highest = max(numbers, key=lambda v: tuple(map(int, v.split("."))))
            versions.append(f"{abi}_{highest}")
    print(f"{path.name} ({', '.join(versions)}) links {', '.join(sorted(imports))}")


def package():
    output = ROOT / "build/Linux-x64.tar.gz"
    output.parent.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent, prefix=".frog-linux-") as stage:
        dest = Path(stage) / "Linux-x64"
        stage_runtime(RELEASE, dest)
        run(LLVM / "bin/llvm-strip", "-o", dest / "frog", RELEASE / "frog")
        audit(dest / "frog")
        shutil.copy2(ROOT / "tools/desktop-quickstart.txt", dest / "README.txt")
        # Resolve relative data and shaders even when launched from another directory.
        launch = dest / "run.sh"
        launch.write_text('#!/bin/sh\nset -eu\ncd "$(dirname "$0")"\nexec ./frog "$@"\n')
        launch.chmod(0o755)

        def portable(info):
            info.uid = info.gid = 0
            info.uname = info.gname = ""
            info.mode = (
                0o755 if info.isdir() or info.name in ("Linux-x64/frog", "Linux-x64/run.sh") else 0o644
            )
            return info

        archive = Path(stage) / output.name
        with tarfile.open(archive, "w:gz", compresslevel=1) as bundle:
            bundle.add(dest, arcname=dest.name, filter=portable)
        archive.replace(output)
    print(f"Packaged {output}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tar", action="store_true", help="Also create build/Linux-x64.tar.gz")
    args = parser.parse_args()
    if not all((SDK / "bin" / tool).is_file() for tool in ("glslc", "spirv-val")):
        raise SystemExit("Run tools/sdk-mac.sh to prepare the Vulkan SDK first.")
    prepare_llvm()
    env = os.environ.copy()
    # Exclude macOS include and library overrides, including Homebrew prefixes.
    for name in ("VULKAN_SDK", "CMAKE_PREFIX_PATH", "CPATH", "CPLUS_INCLUDE_PATH", "LIBRARY_PATH"):
        env.pop(name, None)
    run(
        "cmake",
        "-S",
        ROOT,
        "-B",
        RELEASE,
        "-G",
        "Ninja",
        f"-DCMAKE_TOOLCHAIN_FILE={ROOT}/cmake/linux-x86_64.cmake",
        f"-DFROG_LLVM_MINGW={LLVM}",
        f"-DFROG_LINUX_ROOT={sysroot()}",
        f"-DVulkan_GLSLC_EXECUTABLE={SDK}/bin/glslc",
        "-DCMAKE_BUILD_TYPE=Release",
        "-DBUILD_TESTING=ON",
        env=env,
    )
    run("cmake", "--build", RELEASE, env=env)
    audit(RELEASE / "frog")
    for binary in sorted(RELEASE.glob("*_tests")):
        audit(binary)
    shaders = sorted((RELEASE / "shaders").glob("*.spv"))
    if not shaders:
        raise SystemExit("No SPIR-V shaders were built.")
    for shader in shaders:
        run(SDK / "bin/spirv-val", "--target-env", "vulkan1.3", shader)
    print(f"Validated {len(shaders)} shaders. Cross-build only, no Linux executables were run.")
    if args.tar:
        package()


if __name__ == "__main__":
    main()
