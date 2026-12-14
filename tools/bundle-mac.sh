#!/usr/bin/env bash
# Assemble an ad-hoc signed, local Apple Silicon development app from the release build.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -s)-$(uname -m)" == Darwin-arm64 ]] || { echo 'Run on an Apple Silicon Mac.' >&2; exit 1; }
release=.build/release
sdk=.build/sdk/macOS
[[ -x "$release/frog" ]] || { echo 'Build the release executable with ./run.sh --help first.' >&2; exit 1; }
[[ -r "$sdk/lib/libvulkan_kosmickrisp.dylib" ]] || { echo 'Run tools/sdk-mac.sh first.' >&2; exit 1; }

mkdir -p build
dst="$PWD/build/Frog Engine.app"
if [[ -e "$dst" || -L "$dst" ]]; then
    [[ ! -L "$dst" && -f "$dst/Contents/Resources/frog-development-package" ]] || {
        echo "Refusing to overwrite an unrelated app at $dst" >&2
        exit 1
    }
fi
stage="$(mktemp -d "$PWD/build/.frog-package.XXXXXX")"
trap 'rm -rf "$stage"' EXIT
app="$stage/Frog Engine.app"
exe="$app/Contents/MacOS/frog"
frameworks="$app/Contents/Frameworks"
res="$app/Contents/Resources"
mkdir -p "$app/Contents/MacOS" "$frameworks" "$res/"{data,shaders,vulkan/icd.d,Credits}
touch "$res/frog-development-package"
cp "$release/frog" "$exe"
cp "$release"/shaders/*.spv "$res/shaders/"
cp data/{hud.r8,hud-Inter-OFL.txt,alps.h16.bin,alps.rgba.bin} "$res/data/"
cp tools/alps.md LICENSE "$res/Credits/"
for f in data/swiss.*.bin; do if [[ -f "$f" ]]; then cp "$f" "$res/data/"; fi; done
if [[ -f tools/swiss.md ]]; then cp tools/swiss.md "$res/Credits/"; fi

# Follow the exact SDL3 selected by CMake. Remove build-tree and Homebrew rpaths.
sdl="$(otool -L "$exe" | awk '/libSDL3[.0-9]*\.dylib / {print $1; exit}')"
[[ -f "$sdl" ]] || { echo 'Expected SDL3 as a Homebrew dylib.' >&2; exit 1; }
cp -L "$sdl" "$frameworks/libSDL3.0.dylib"
cp -L "$sdk/lib/"{libvulkan.1.dylib,libvulkan_kosmickrisp.dylib} "$frameworks/"
cp "$(dirname "$sdl")/../LICENSE.txt" "$res/Credits/SDL3.txt"
cp "$sdk/../Licenses/LICENSE.txt" "$res/Credits/Vulkan-SDK.txt"
manifest=libkosmickrisp_icd.json
sed 's|../../../lib/libvulkan_kosmickrisp.dylib|../../../Frameworks/libvulkan_kosmickrisp.dylib|' \
    "$sdk/share/vulkan/icd.d/$manifest" > "$res/vulkan/icd.d/$manifest"
grep -Fq '../../../Frameworks/libvulkan_kosmickrisp.dylib' "$res/vulkan/icd.d/$manifest"
chmod u+w "$frameworks/"*.dylib
edits=(-change "$sdl" '@rpath/libSDL3.0.dylib')
while IFS= read -r path; do
    edits+=(-delete_rpath "$path")
done < <(otool -l "$exe" | awk '/cmd LC_RPATH/ {getline; getline; sub(/^ *path /,""); sub(/ \(offset .*/,""); print}')
install_name_tool "${edits[@]}" -add_rpath '@executable_path/../Frameworks' "$exe"
install_name_tool -id '@rpath/libSDL3.0.dylib' "$frameworks/libSDL3.0.dylib"

cat > "$app/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Frog Engine</string>
  <key>CFBundleIdentifier</key><string>com.goldflag.frog-engine</string>
  <key>CFBundleExecutable</key><string>frog</string>
  <key>CFBundleIconFile</key><string>Frog.icns</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.1</string>
  <key>CFBundleVersion</key><string>1</string>
  <key>LSMinimumSystemVersion</key><string>26.0</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
mkdir "$stage/Frog.iconset"
clang -fobjc-arc -framework AppKit tools/icon-mac.m -o "$stage/icon-mac"
"$stage/icon-mac" "$stage/Frog.iconset"
iconutil -c icns "$stage/Frog.iconset" -o "$res/Frog.icns"
plutil -lint "$app/Contents/Info.plist"

for dylib in "$frameworks/"*.dylib; do
    codesign --force --sign - --timestamp=none "$dylib"
done
codesign --force --sign - --timestamp=none "$app"
codesign --verify --deep --strict "$app"

# Replace only a previously generated bundle, after signing and verification.
if [[ -e "$dst" ]]; then mv "$dst" "$stage/previous.app"; fi
if ! mv "$app" "$dst"; then
    if [[ -d "$stage/previous.app" ]]; then mv "$stage/previous.app" "$dst"; fi
    exit 1
fi
echo "Ready: $dst"
