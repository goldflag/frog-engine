# Regional buildings

The [vector decoder](vector_tiles.md) knows the footprint and often the height of a building. It can receive a colour too. It generally has no photograph of that facade, detailed roof survey or construction date. The renderer estimates those characteristics. The location hints use broad geographic ranges and graded urban centres. They are unsuitable for identifying the use, age, materials or ownership of an individual property.

## Appearance

[Regional recipes](../src/regions.hpp) pair a wall finish with a swatch, a roof covering and a probability of curtain glazing. Glass is more common in tall buildings and near commercial centres. One recipe serves the zoom 14 [footprints](../src/vector_buildings.cpp) and the zoom 13 [distant blocks](../src/distant.cpp). A block's geographic seed is stable across decode and upload. The two levels have different footprints, so individual buildings can still change at the transition. The baked Bay Area chart keeps its own survey colours and dimensions.

Representative photographs guided the following choices. The renderer does not load these photographs.

| Setting | Visible cues |
| --- | --- |
| [Paris zinc roofs](https://commons.wikimedia.org/wiki/File%3AFameux_toits_en_zinc_de_Paris.jpg), [chimneys](https://commons.wikimedia.org/wiki/File%3ARoofscapes_and_chimneys_in_Paris.jpg) and [Boulevard Haussmann](https://commons.wikimedia.org/wiki/File%3ABoulevard_Haussmann%2C_rue_de_Courcelles%2C_Paris_8e.jpg) | Pale limestone, a steep slate lower pitch, zinc trays, dormers and banks of chimney pots |
| London’s [Georgian terraces](https://commons.wikimedia.org/wiki/File%3AWilkes_Street_Georgian_terraced_houses.jpg) and [Old Marylebone Road](https://commons.wikimedia.org/wiki/File%3ALondon_-_Old_Marylebone_Road_facades.jpg) | Buff and brown stock brick, stone surrounds, sash windows, fanlights and muted roof finishes |
| [New York](https://commons.wikimedia.org/wiki/File%3ARooftop_water_tanks_and_city_towers%2C_New_York_City.jpg) | Dark masonry, expressed stone piers, office glazing, setbacks and rooftop water tanks |
| [Milan from the Duomo](https://commons.wikimedia.org/wiki/File%3AFull_Milan_skyline_from_Duomo_roof.jpg) and [nearby apartments](https://commons.wikimedia.org/wiki/File%3AApartment_building_near_the_Duomo_in_Milan.jpg) | Warm render, hinged shutters, individual iron balconies and clay roofs interspersed with sheet metal and gravel |
| [Minato, Tokyo](https://commons.wikimedia.org/wiki/File%3AMinato_City%2C_Tokyo%2C_Japan.jpg) | Tiles, apartment railings, ceramic roofs, glazed offices and mechanical plant |
| [San Francisco](https://commons.wikimedia.org/wiki/File%3ASan_Francisco_Row_houses.jpg) | Painted timber, stucco and contrasting window trim |
| [Grindelwald](https://commons.wikimedia.org/wiki/File%3AGrindelwald%2C_chalets.jpg) | Dark timber above pale plinths and pitched roofs |

The [wall shader](../shaders/building_walls.glsl) bounds highly saturated map swatches to a plausible reflectance range. Close masonry uses [surface scans](materials.md) when available. Nearby building heights reduce diffuse sky exposure in street canyons. Roughness and a GGX highlight vary by material, and a wider highlight covers unresolved panes. Specular sunlight fades towards the local horizon where shadow maps stop resolving occlusion. [Roof finishes](../shaders/building_roofs.glsl) use the local metre grid. Small patterned features fade with projected size. [Nearby facade meshes](facades.md) follow the same bay and eave heights.

Separate weights for dense housing, older districts and office centres bias the selection within a city. A West End building is more likely to have pale stone than a terrace in Islington. An older loft in SoHo is more likely to have brick piers and air conditioners than an office tower in Midtown. Curtain walls use one of five systems with different glass coatings and mullion layouts. Close views add projecting slab edges or fins where clearance permits. Rooms share blinds across groups of panes. The display behind a shop window sits at a different depth from the storefront glazing.

The 32-layer material array adds plaster, board-formed concrete, clay and slate scans. The 16-layer array retains the previous masonry scans and procedural roof courses. Missing scans fall back to the base palette and shader patterns. Roof lighting uses the actual pitch of the envelope plus smaller ridges and valleys inferred from its plan. These interior roof divisions, repair patches, skylights and distant dormers are shading details. Close dormers have projecting cheeks, a sash and a lid on suitable slopes.

Night views of [One World Trade Center](https://commons.wikimedia.org/wiki/File%3AOne_World_Trade_Center_Offices_Illuminated_at_Night.jpg) and [lit offices](https://commons.wikimedia.org/wiki/File%3ACity_office_lights_%28Unsplash%29.jpg) show the underside of the next floor from street level and silhouettes against the back wall when viewed horizontally. The near shader places strip lights on a ceiling plane and intersects rows of desks and partitions. Their contrast fades with pixel size, leaving the shared [tenant lighting](../shaders/city_light.glsl) at distance.

When a corner or kerb obstructs a frontage, the [detail generator](../src/facade_details.cpp) tests up to three shorter runs of whole bays. A clear run retains the existing window pitch. Individual awnings, signs and balconies still obey the kerb and neighbouring parcel clearances.

## Street and roofline variation

The [house fitter](../src/housing.hpp) uses a measured outline and local building stock to estimate the ridge axis, pitch and covering of compact houses. A hipped roof pulls the ends of a rectangular ridge inward. The two triangular end walls then become pitches and keep the same vertex count. An irregular house keeps its original returns. Supplied colours and overall heights survive fitting. Only an estimated height includes an allowance for a newly inferred attic.

On a single page the [decoder](../src/vector_buildings.cpp) finds pairs of identical long walls on neighbouring British houses. A run of matching lots can share eaves, slope and masonry. A clipped outline or a join with more than two owners stays independent. A gap, tile boundary or change in the measured overall height can still break the skyline.

The existing rooftop draw can add eaves, soffits and flues as the view approaches. Near buildings can carry narrow timber sashes, rainwater pipes, sliding doors, balcony returns or a porch. The porch needs measured room between the footprint and the street, adequate pedestrian clearance and a shallow crossfall under its outer posts. Roof trim and individual fixtures are visual approximations. Picking follows the main pitched envelope.

| Reference | Interpretation |
| --- | --- |
| [Headingley rooflines](https://commons.wikimedia.org/wiki/File:Roof-tops_in_Headingley.jpg), [Harehills](https://commons.wikimedia.org/wiki/File:HarehillsTerrace2a.jpg), [Heathfield Terrace](https://commons.wikimedia.org/wiki/File:2-8_Heathfield_Terrace.jpg) and [Bath](https://commons.wikimedia.org/wiki/File:Terraced_houses.jpg) | Shared ridges, brick stacks and dark slate, with warm limestone in Bath |
| [Tokyo roofs](https://commons.wikimedia.org/wiki/File:Tokyo_roofs.jpg) and [a narrow residential street](https://commons.wikimedia.org/wiki/File:Setback_in_Tokyo.jpg) | Glazed ceramic tiles, metal fascias, deep eaves and compact upper galleries |
| [Three-deckers](https://commons.wikimedia.org/wiki/File:Three_deckers.jpg) and [Cambridge houses](https://commons.wikimedia.org/wiki/File:Cambridge-3deckers.jpg) | Painted clapboard, open upper porches, aligned posts and balusters |
| [Florence from the Duomo terrace](https://commons.wikimedia.org/wiki/File:Florence_from_the_Duomo_terrace_%2861408p%29.jpg) | Ochre plaster, terracotta roofs and mixed ages of fired tiles |

For compact offline examples run `uv run tools/city_starter.py` with one of `headingley`, `bath`, `hachioji`, `somerville` or `florence`. These areas also have optional [canopy-height observations](canopy_tiles.md).

## Towers and office blocks

The [tower shader](../shaders/tower_facades.glsl) uses the region, wall finish and height above the ground floor. The [Manhattan survey](manhattan_survey.md) also supplies a construction period and land use. The window grid stays registered across the measured setbacks. Small details such as the angle of a blind, the material of a spandrel and the grouping of lit offices are inferred. The renderer uses the existing interior atlas, reflected sky and surrounding building heights. It does not load the reference photographs.

| Reference | Cues used in the renderer |
| --- | --- |
| New York’s [500 Fifth Avenue](https://s-media.nyc.gov/agencies/lpc/lp/2427.pdf#page=8) in [a view from the Empire State Building](https://commons.wikimedia.org/wiki/File:Buildings_surrounding_5th_and_43rd,_Midtown_Manhattan.jpg) | Buff brick piers between dark window strips, paired openings at the shoulders and light terra cotta at the crown |
| The [Seagram Building](https://sah-archipedia.org/buildings/NY-01-061-0005) on [Park Avenue](https://commons.wikimedia.org/wiki/File:Seagram_Building_Nov_2025_05.jpg) | Bronze mullions, recessed glazing and warm offices above the pavement |
| Tokyo’s [Shin-Marunouchi Building](https://www.ibecs.or.jp/jsbd/AK/features.htm) and [offices seen from the Imperial Palace plaza](https://commons.wikimedia.org/wiki/File:Buildings_in_Marunouchi_Area_from_Imperial_Palace_Plaza_4.JPG) | Paired fins, projecting horizontal sunshades and tiled spandrels |
| London’s [One Canada Square](https://worldstainless.org/wp-content/uploads/2025/03/One_Canada_Square.pdf) and the [City from St Paul’s Cathedral](https://commons.wikimedia.org/wiki/File:City_skyline_(49229620796).jpg) | Cool glazing and light metallic pressure plates |

Flat New York survey records at least 24 m tall use the spare run and rise bits of the roof word. [SurveyWall](../src/regions.hpp) stores the common height to the nearest metre and reserves period 7 for interwar brick shafts with projecting piers. These piers are drawn in the existing building batch and cast shadows. Upper caps can use the existing equipment batch if the footprint contains a clear disc around its centre. The clearance stays negative on those sections so terrain sampling and picking still follow the shared ground anchor. The picker follows the primary surveyed volumes. It omits individual piers and rooftop fixtures.

## Roof profiles

The supplied top elevation stays fixed. Pitched and stepped envelopes descend to the eave. Each accepted inset preserves the orientation of the original wall strips and cap triangles. An acute return can require a different diagonal valid on both surfaces or a smaller inset. A doubled courtyard bridge continues along the actual adjacent walls, leaving the courtyard open. Complex outlines over 80 points, clipped buildings, raised parts and failed insets retain a flat cap. The [picker](../src/picking.cpp) intersects the same sections as [city.vert](../shaders/city.vert). Small [roof attachments](../shaders/building_services.glsl) can rise above the cap and are omitted from picking.

A mansard has a steep lower slope occupying 71% of the attic height and a shallower upper slope leading to the cap. For small cottages with a return or porch, the renderer splits each footprint triangle crossing the longitudinal ridge. This seats both pitches on the full outline. In the Alps a guessed height includes extra attic space, and the foundation extends downslope. Surveyed heights and the clearance below raised parts take precedence.

The GPU building record stays at 80 bytes. The last equipment component is a numeric float holding an exact integer. See [the shader layout](../shaders/architecture.glsl).

| Bits | Meaning |
| --- | --- |
| 0–3 | Geographic family |
| 4–6 | Wall finish |
| 7–9 | Roof finish |
| 10–11 | Profile code, zero for flat or gabled buildings, one for a slope, two for a setback and three for a mansard |
| 12–17 | Horizontal inset in eighths of a metre, or the fraction removed from each end of a fitted ridge in steps of 1/128 |
| 18–23 | Rise in quarters of a metre, or eighths on fitted houses with paint bit 27 set |

Paint bit 30 flags joined contours. On paged buildings bit 31 reserves up to three extra groups of rooftop equipment. The baked Bay chart keeps its retail flag in the same bit. The original RGB and house, industrial, glazing, gable and period bits remain in place.

Each extra strip uses six vertices per footprint edge in an existing indirect bin. Setbacks and mansards each use two strips. Four-corner gables keep the 42-vertex template. An irregular gable with `n` corners reserves `15*n + 9*(n-2)` vertices. Extra plant groups consume 90 vertices each, subject to available bin space and a budget based on the area of the footprint.

The [region tests](../tests/region_tests.cpp) and [facade tests](../tests/facade_tests.cpp) cover classification, packing, source dimensions, courtyard edges, roof orientation, draw bounds, dormer and slab placement and ray hits. In a build configured with testing enabled, run

```sh
cmake --build .build/release --target region_tests facade_tests vector_tile_tests distant_tests picking_tests
ctest --test-dir .build/release -R '^(regions|facade_details|vector_tile|distant|picking)$' --output-on-failure
```
