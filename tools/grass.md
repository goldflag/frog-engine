# Grass at walking height

The renderer grows grass from the same [Bay survey](bay_surface.md), [city tiles](vector_tiles.md) and [elevation pages](tiles.md) as the terrain. It needs no separate grass assets. The `--no-trees` option also disables this pass.

## Placement

[Grass vertices](../shaders/grass.vert) generate three overlapping 128 × 128 grids of candidate plants. Near San Francisco their cell sizes are approximately 10, 24 and 58 cm. Each plant has a stable integer key in the zoom 13 Mercator grid. The key controls its position within the cell, which way its leaves grow and which species it resembles. The grid wraps at the date line. The range varies with latitude and reaches about 36 m in San Francisco. The plants fade as the eye climbs from 31 to 62 m above them. The renderer skips the draw above 65 m over the ground under the eye.

The [shared placement rules](../shaders/grass.glsl) use aerial colour to find open Bay lawns and canopy coverage to find woodland. They test the Bay water, building shade and road masks. On vector tiles they also check the roof field and the nearest mapped street segment, including its sidewalk. Beyond the regional surveys and vector coverage, only imagery from zoom 13 or finer can seed grass. Missing features and coarse or misregistered masks can leave gaps or misplaced tufts.

At the [Ferry Building](bay_streets.md#ferry-building-approach), the plaza paving and grass blades share the outlines of the planted beds. Elsewhere on the Bay chart, the road mask reserves up to 4.14 m beyond the carriageway to keep sidewalk slabs and driveway aprons clear.

Each root samples three corners through [the terrain height shader](../shaders/terrain_height.glsl) and interpolates across the same diagonal as `patchIndices()` in [world.cpp](../src/world.cpp). Keep the cell spacing and phase in `rootHeight()` aligned with the innermost terrain ring. The fans follow the local slope at the base. Their tips bend in travelling gusts.

## Appearance

The [main scene draw](../src/gpu.cpp) submits 12 vertices per instance with no vertex buffer. Two fixed, double-sided planes carry crossing fans of tapered grass blades, broader leaves, dry seed heads or a stem and an inclined flower. The [fragment shader](../shaders/grass.frag) cuts the silhouette and writes depth only where plant tissue is present. The grass receives building, tree and cloud shadows. It approximates shade between blades by darkening their bases. The individual blades do not cast shadows into the scene.

Mapped woodland and dark, green canopy in detailed aerial imagery support a sparser understorey. Paired fern fronds share a root. Their curved central ribs carry alternating leaflets with tapered, serrated edges. Shorter grass leaves patches of moss and litter visible between ferns. The average woodland floor colour fades over a longer range than the fine ground pattern, so a grazing view keeps the hue as detail disappears. Compare the [trees and understorey near Mount Fuji](foliage.md#visual-checks) in sun, rain and snow.

Rain darkens leaves and strengthens highlights. Snow covers the short grass first and leaves scattered taller stems visible. These effects follow the current weather profile. The renderer keeps no snow-depth history. The ground between plants shares their patch pattern, and the outer tufts pick up the local survey colour as they disappear.

With a calendar date, grass and mapped park lawns share the [season model](foliage.md#seasonal-foliage) used by the trees. A spring flush favours wildflowers. Dormant grass grows shorter and dry stems remain above the soil. Autumn leaf litter gathers in patches, especially under trees. Small leaves lie flush on the terrain. The nearest grass grid places larger, curled leaves along the local slope. The placement follows woodland cover and seasonal timing, so it cannot track a particular leaf from a branch to the ground.

## Visual checks

Run from the repository root with the local terrain assets and the relevant city tiles available. Try `--weather snow` and `--weather rain` at the same camera to check the vegetation against the terrain.

```sh
./run.sh --ground 37.76918 -122.4845 1.4 136 -14 --fov 52 --hour 18.2 --weather clear
./run.sh --ground 48.85415 2.2985 1.7 319 -18 --fov 65 --hour 13.5 --weather clear
./run.sh --ground 46.608 8.012 1.35 28 -36 --fov 57 --hour 14.4 --weather clear
./run.sh --ground 40.7778 -73.9695 1.8 77 -24 --fov 57 --hour 13 --date 2026-11-14 --weather clear
```

Compare the first view with the open lawn and shaded turf in [Golden Gate Park trees](https://commons.wikimedia.org/wiki/File:Golden_Gate_Park_trees.jpg). Inspect the verge in Paris for grass crossing the paved edge. On the Swiss slope, check that stems stay attached as the camera moves. [Grass and clovers](https://commons.wikimedia.org/wiki/File:Grass_and_clovers.JPG) and [a meadow near Grindelwald](https://commons.wikimedia.org/wiki/File:BerneseAlps.JPG) give close and distant references for blade density and flower grouping. For the last view, compare November with `--date 2026-04-28`. Look for dry fronds, [fallen leaves](https://commons.wikimedia.org/wiki/File:Fallen_leaves_of_Ginkgo.jpg) and patches of spring flowers. The photographs served as visual references only.
