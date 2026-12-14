# Trees and the foliage atlas

Rebuild **both** foliage files when upgrading. The new 2∶1 layout adds elevated views and larger close-up shoots. An existing square pack still loads with the previous projection set. Keep the raw and compressed files from the same bake.

Run these commands from the repository root using Python 3.11 or newer and curl.

```sh
uv run tools/foliage.py
uv run tools/texture_pack.py foliage
uv run tools/foliage.py --verify
uv run tools/texture_pack.py --verify foliage
```

The [baker](foliage.py) generates branches, broad leaves, needle sprays and distant crowns from seeded geometry. The first bake downloads the 1K diffuse and OpenGL normal maps for Rob Tuytel's [Bark Brown 02](https://polyhaven.com/a/bark_brown_02) and Dimitrios Savva's [Pine Bark](https://polyhaven.com/a/pine_bark), released under [CC0 by Poly Haven](https://polyhaven.com/license). It caches the four JPEGs in `.build/materials/` and checks their [SHA-256 digests](foliage.sha256) before use. Copy those files into the cache to build offline. Both verification commands work without the scans or a network connection.

The linear 4,096 × 2,048 RGBA8 image occupies 32 MiB. Verification checks all silhouettes, transparent margins, stem alignment and both bark scans. The BC7 mip chain runs down to 8 × 4. The loader and desktop packager prefer that chain when it is at least as recent as the raw file.

| File | Size | Apple Silicon reference SHA-256 |
| --- | --- | --- |
| `data/foliage.rgba.bin` | 32 MiB | `9322f92597d567e3a93840fdf00421e1125613300aa99bd0ceb047c44ee13f7f` |
| `data/foliage.bc7.bin` | 10.67 MiB | `75122a07aa589c9e87d24c703b8822e62edc8501b39aa133b57e40d914c39376` |

## Layout and filtering

The left half retains the square pack’s four columns, numbered from zero in row-major order. Each 512 × 512 tile starts at its lowest row.

| Tile | Contents |
| --- | --- |
| 0–7 | Broadleaf crowns with separate leaders and lateral forks |
| 8–11 | Tapered conifers with whorls of branches |
| 12 | Four 256 × 256 broadleaf sprays, each rooted at bottom centre |
| 13 | Two 256 × 512 bark maps covering 1 m and 2 m squares respectively |
| 14 | Four 256 × 256 conifer sprays with ranks of needles |
| 15 | Two broadleaf and two conifer crowns seen from above |

In the right half, cells opposite 0–11 each hold four 256 × 256 views of the same tree at elevations of 22.5°, 45°, 67.5° and 90°. The final row holds four 512 × 512 sprays for [close foliage](../shaders/shoot.glsl). Each twig has smaller lateral shoots carrying individual blades with a midrib and a curled margin.

The baker projects the closest stem or leaf into each silhouette texel. Red and green store projected surface normals. Blue records brightness, reserving its low range for wood. RGB is multiplied by coverage. [The shared cutout shader](../shaders/leaves.glsl) divides by the filtered alpha to recover the mean over covered texels. It clamps the mip footprint to the selected subtile and limits blur on steeply inclined shoots.

Tile 13 stores tangent-space normal XY in red and green, relative linear luminance in blue and a warm-to-lichen colour variation in alpha. [The bark shader](../shaders/tree.frag) wraps each scan around the trunk and along the branches at its survey scale, staggering the grain between repeats.

## Geometry and limits

The [regional tree records](landcover.md) and [streamed vector tiles](vector_tiles.md) provide position, height, a conifer hint and a variation seed. [The culling pass](../shaders/cull.comp) plants nearby roots on the same terrain triangles as [the grass](grass.md). It preserves the surveyed planting height for rooftop gardens. On streamed terrain it shortens inferred growth above a grade of 43% and progressively excludes near-vertical rock. This gradient test skips surveyed street trees and Central Park. The [canopy height pages](canopy_tiles.md) add dense tropical and coastal stands where present.

[The vertex shader](../shaders/tree.vert) draws three levels of detail. Their [distance limits](../shaders/district.glsl) vary by tree. The [draw table](../src/district.cpp) reserves 6, 102 and 6,294 vertices respectively, including the faces used in a transition.

* The far crown uses one quad. The wide atlas interpolates two neighbouring views, correcting the angle for the height and width of the individual tree. The overhead view remains fixed to the chart as the camera rotates. Screen size and distance gradually thin the forest out to 6.5 km.
* Inside roughly 150–460 m, sixteen additional sprays follow the main branches. Their contribution fades before the next draw bin. Shrubs use up to sixteen fixed fans instead, switching to silhouettes at roughly 118–192 m.
* Inside roughly 40–87 m, [solid trunks, root flares and tapered branches](../shaders/branches.glsl) replace the silhouette through complementary screen masks. Broadleaves have eight paired scaffold forks, 48 secondary branches and 384 leaf sprays. Conifers use sixteen whorls of four boughs, pendant needle sprays and a central spire. These shoots stay fixed to their growth axes as the eye turns.
* [Street palms](../shaders/palm.glsl) keep their geometry for 3.1 times that distance. Each mesh has 96 trunk faces and 78 twelve-face strips. Feather palms use a gently twisted ribbon per frond with a pleat on each leaflet. Fan palms fold the blades about the stalk. The oldest leaves form a dry skirt. Six strips on some date palms carry ripening fruit in summer and autumn, an estimate of the tree’s sex and pruning history.
* Shadows use one silhouette per tree. The culling pass skips a caster when a conservative segment along the sunlight stays outside a side of the camera frustum. The colour pass estimates the path to the sun through the rest of a crown. Leaf transmission, specular highlights and the shared [canopy pigments](../shaders/canopy.glsl) differentiate dense stands, exposed shoot tips and wet bark.

Keep the crown bases in `branches.glsl` aligned with the first column of `BROADLEAF` and `CONIFER` in the baker. Keep the draw counts and culling capacities in step with the shader ranges.

The visible tree and its shadow share a wind field anchored at the root. Individual tips flutter independently. Rain darkens bark and sharpens highlights. Snow settles on exposed boughs, including the upper sides of bare branches. The current weather controls these effects. The renderer keeps no snow-depth history.

## Seasonal foliage

Use `--date YYYY-MM-DD`, `--utc YYYY-MM-DDTHH:MM:SSZ` or the optional `date` column in a [camera list](../src/camera_list.cpp). Undated flights keep full summer foliage. At the same date, changing the weather controls surface wetness, snow and wind while preserving the stage of leaf growth.

The [season model](../shaders/phenology.glsl) estimates leaf-out and autumn colour from latitude, elevation and regional climate. The southern growing season shifts by half a year. Lower, milder Pacific coastal stands keep more evergreen broadleaves. Conifers and palms retain their foliage. Neighbouring trees share some timing and colour, and stable variation between trees spreads the change across several weeks. Some smaller urban trees flower briefly before leaf-out. These are estimates. The source maps cannot establish exact species, historical bloom dates or branch structure.

[Leaf colour](../shaders/phenology_color.glsl) changes first on exposed tips. Whole groups of leaves appear and drop on each shoot. The atlas records only the foremost surface at each texel, so [the cutout shader](../shaders/phenology_wood.glsl) traces a tapered stem and lateral twigs behind missing leaves. The distant crown and [shadow](../shaders/leaves.frag) use the same curved trunk and branch layout. The shadow map resolves the larger forks and omits subpixel twigs. Bare crowns bend less in wind. The mesh and texture budgets stay fixed. Flat shoots can still be visible at arm’s length.

## Visual checks

Use the following ground views with the relevant terrain pages available.

```sh
./run.sh --ground 37.7692 -122.4901 1.9 56 13 --fov 54 --hour 16.3 --weather fair
./run.sh --ground 46.608 8.012 2.4 33 6 --fov 60 --hour 14.5 --weather clear
./run.sh --ground 35.433 138.723 1.9 209 6 --fov 58 --hour 14.6 --weather clear
```

Compare the high forks and open lower limbs with [Golden Gate Park](https://commons.wikimedia.org/wiki/File%3AUncle_John%27s_Tree_at_Golden_Gate_Park_June_2022.jpg), and the drooping branch tiers with [spruce at Engelberg](https://commons.wikimedia.org/wiki/File%3APicea_abies_Engelberg_1.jpg). Check the woodland floor against [Aokigahara forest](https://commons.wikimedia.org/wiki/File%3AAokigahara_forest_01.jpg). These photographs served as visual references only.

For a seasonal comparison, keep the same pose and weather and vary the date. The first view looks up through the Ramble in Central Park. The second looks down from 68 m above the ground.

```sh
./run.sh --ground 40.7778 -73.9695 1.8 77 14 --fov 57 --hour 13 --date 2026-01-18 --weather snow
./run.sh --ground 40.7778 -73.9702 68 69 -28 --fov 44 --hour 13.1 --date 2026-11-08 --weather clear
```

Check the gaps between limbs against [New York in snow](https://commons.wikimedia.org/wiki/File:Central_Park_NYC_2026_snow.jpg) and [elms in early spring](https://commons.wikimedia.org/wiki/File:Elms_in_Central_Park,_NYC_-_IMG_5714.JPG). Compare adjacent crowns in [Central Park in November](https://commons.wikimedia.org/wiki/File:2026-11-18_13_54_21_Autumn_view_northeast_across_the_Great_Hill_within_Central_Park_in_Manhattan,_New_York_City,_New_York.jpg). In Tokyo, compare the pale clusters at [Chidorigafuchi in April](https://commons.wikimedia.org/wiki/File:Cherry_blossoms_in_Chidorigafuchi.jpg) with [ginkgo colour in late November](https://commons.wikimedia.org/wiki/File:Ginkgo_trees_in_autumn_colours_along_a_street_near_Miyakezaka_in_Chiyoda,_Tokyo.jpg). The photographs guide the appearance. The renderer generates the foliage independently.
