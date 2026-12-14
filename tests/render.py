"""Exercise the actual Vulkan renderer, with no reference images or window system."""
import argparse
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--exe", type=Path, default=root / ".build/release/frog")
parser.add_argument("--validation", action="store_true")
args = parser.parse_args()
command = [args.exe.resolve(), "--clean", "--size", "800x500"]
if args.validation:
    command.append("--validation")


def run(*options):
    result = subprocess.run([*command, *map(str, options)], stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT, text=True)
    if result.returncode or "VUID-" in result.stdout or "Validation Error" in result.stdout:
        raise RuntimeError(f"{options} failed\n{result.stdout}")
    return result.stdout


def still(*options):
    path = temp / "still.png"
    if path.exists():
        path.unlink()
    run(*options, "--still", path, "--frames", 1)
    return path.read_bytes()


(root / ".build").mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=root / ".build") as scratch:
    temp = Path(scratch)
    views = [("--view", i) for i in range(1, 5)] + [
        ("--time", 37.25, "--fov", 23),
        ("--view", 1, "--orbit"),
        ("--at", 46.55, 8, 24000, 0, -85, "--orbit"),
        ("--at", 46.55, 7.98, 4500, 93, -68),
        ("--at", 46.53, 8.2, 1700, 315, 7, "--no-detail"),
    ]
    for view in views:
        if still(*view) != still(*view, "--no-cull"):
            raise RuntimeError(f"Culling changed pixels for {view}")
    print(f"Culling matches the complete mesh in {len(views)} views.")
    info = run("--sequence", temp, "--frames", 3, "--hz", 60)
    frames = [(temp / f"frame-{i:06}.png").read_bytes() for i in range(3)]
    if len(set(frames)) != 3 or frames[0] != still() or frames[2] != still("--time", 2 / 60):
        raise RuntimeError("Fixed-step capture diverged from the corresponding camera time")
    if "Swiss inset" in info and frames[0] == still("--no-detail"):
        raise RuntimeError("The Swiss inset made no difference")
    print("Fixed-step capture and terrain selection passed.")
