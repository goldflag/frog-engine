# Source from the checkout root. Keep the loader, driver and validation layers project-local.
if [[ "$(uname -s)" == Darwin ]]; then
  export VULKAN_SDK="${VULKAN_SDK:-$PWD/.build/sdk/macOS}"
  export VK_DRIVER_FILES="${VK_DRIVER_FILES:-$VULKAN_SDK/share/vulkan/icd.d/libkosmickrisp_icd.json}"
  export VK_LAYER_PATH="${VK_LAYER_PATH:-$VULKAN_SDK/share/vulkan/explicit_layer.d}"
  export DYLD_LIBRARY_PATH="$VULKAN_SDK/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}"
  export PATH="$VULKAN_SDK/bin:$PATH"
fi
