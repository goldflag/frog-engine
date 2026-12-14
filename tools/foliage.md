# Tree atlas

Run `uv run tools/foliage.py` from the repository root before using the tree layers. The script needs Python 3.11 or newer. It generates all trunks, branches, leaf sprays, shading and masks from seeded geometry. It uses no artwork or geographic inputs. The separate regional tree files supply positions, heights, conifer flags and variation seeds.

The output is `data/foliage.rgba.bin`, a 16 MiB raw 2048 × 2048 RGBA8 UNORM image. Run `uv run tools/foliage.py --verify` to check the existing file's dimensions, masks, coverage and trunk alignment. Both commands print the SHA-256 digest. The reference bake on Apple Silicon produced `0e1b043fb9682c5f45f5a04f9ecc6c2da4f6587906fd755f761a4c0a0a391bc5`.

After a bake, `uv run tools/texture_pack.py foliage` generates a GPU-ready BC7 chain down to 4 × 4. It takes 5.33 MiB. The loader and desktop packager prefer this copy when it is at least as recent as the raw file. See [canopy and tree locations](landcover.md).

## Layout and filtering

Each 512 × 512 tile starts at its lowest row. The 4 × 4 grid contains eight broadleaf trees, four conifers, two broadleaf sprays, one conifer spray and one overhead crown in row-major order. The trunks start at the horizontal center. The first limb heights in `tools/foliage.py` and the corresponding `starts` values in `shaders/tree.vert` should agree.

A depth buffer selects the nearest leaf or limb at each texel. Gradients of the filtered depth at three scales yield the two components of the surface normal in red and green. Blue carries leaf brightness with a low reserved value for wood. Alpha carries coverage. Empty pixels have zero in all four channels, so dividing the filtered RGB by alpha recovers the mean over visible foliage. Keep the texture linear, generate standard mipmaps and avoid any color conversion. Both the main pass and the shadow pass use the coverage test in `shaders/leaves.glsl`.

## Geometry and limits

Each far tree uses a single quad. A steep view blends the side silhouette into an overhead crown anchored to the chart. The medium range adds two stationary crossing quads. Near trees add 21 smaller sprays around the trunk. The detail fades out over the approach to each culling distance, staggered by the tree's seed. Shadow casters use the main silhouette oriented toward the sun.

The tree shapes are procedural approximations. At flight distances they preserve a detailed outline on a small vertex budget. At arm's length the flat sprays can become apparent. The closest cards fade as the camera passes through a crown. Individual branches, collision and species identification would need additional geometry or data.
