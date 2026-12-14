#!/usr/bin/env bash
# Installs only the core Vulkan SDK into this checkout. No sudo or /usr/local changes.
set -euo pipefail
cd "$(dirname "$0")/.."
version=1.4.363.1
sha=a65c707cf0a32bf8c2ca6b9af1985b7af61dbadfc19b352dae51a323f3a547a6
if [[ -x .build/sdk/macOS/bin/glslc ]]; then exit 0; fi
mkdir -p .build/tools .build/logs
if [[ ! -f .build/tools/vulkan.zip ]]; then
  curl --retry 2 -fL "https://sdk.lunarg.com/sdk/download/$version/mac/vulkansdk-macos-$version.zip" -o .build/tools/vulkan.zip.part
  mv .build/tools/vulkan.zip.part .build/tools/vulkan.zip
fi
echo "$sha  .build/tools/vulkan.zip" | shasum -a 256 -c -
unzip -qo .build/tools/vulkan.zip -d .build/tools
installer="vulkansdk-macOS-$version"
".build/tools/$installer.app/Contents/MacOS/$installer" --root "$PWD/.build/sdk" --accept-licenses --default-answer --confirm-command install com.lunarg.vulkan.core copy_only=1 > .build/logs/sdk.log 2>&1
test -x .build/sdk/macOS/bin/glslc
