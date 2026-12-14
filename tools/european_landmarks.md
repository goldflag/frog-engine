# Paris and London landmarks

[European landmarks](../src/european_landmarks.cpp) and [Westminster](../src/westminster.cpp) build twelve original meshes in metres. Each landmark has one map pin, one mesh and one exclusion rectangle in its local frame. The [mesh builder](../src/mesh_builder.hpp) rotates the geometry into east, up and south coordinates. The [city stream](../src/city_stream.cpp) places it on the local terrain and suppresses overlapping procedural buildings. Tower Bridge uses the river datum and also replaces generated road decks.

Positions, bearings, wing outlines and span locations were checked against the starter tiles from [OpenFreeMap](https://openfreemap.org/) with data from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The models use code and material colours only. The linked photographs were visual references and are absent from the runtime assets.

## Paris

| Landmark | Geometry and references |
|---|---|
| Eiffel Tower | [Gustave Eiffel's 1902 description](https://fr.wikisource.org/wiki/Page:Eiffel_-_La_tour_Eiffel_en_1900,_1902.djvu/40) gives the leg centres, inclination and gallery elevations. The [following page](https://fr.wikisource.org/wiki/Page:Eiffel_-_La_tour_Eiffel_en_1900,_1902.djvu/41) gives the 74 m arches, the first floor opening and the transition to a single box section narrowing from 31.70 to 10 m. A cubic curve approximates that taper. The [current mast](https://www.toureiffel.paris/en/the-monument/key-figures) brings the total height to 330 m. |
| Arc de Triomphe | Four piers support two intersecting open vaults. The [Centre des monuments nationaux](https://www.paris-arc-de-triomphe.fr/enseignants/ressources-pedagogiques/documents/dossier-pedagogique-l-arc-de-triomphe#page=7) gives the outside dimensions and heights. [Université de Nantes](https://irem.univ-nantes.fr/wp-content/uploads/2022/07/arc-de-triomphe-demarche.pdf#page=1) gives opening widths of 14.62 and 8.44 m. Layered relief suggests sculpture from the air. |
| Louvre Pyramid | The [museum's description of the Cour Napoléon](https://www.louvre.fr/en/explore/the-palace/a-pyramid-for-a-symbol) informs the 21 m pyramid, triangular basins and diamond glazing. The three smaller pyramids sit on a gently graded court. Turning its exclusion rectangle diagonally keeps the enclosing palace visible. |
| Notre-Dame de Paris | The [cathedral plan](https://www.notredamedeparis.fr/en/understand/architecture/plans/) sets the width, west towers and transept. An octagonal lantern supports the [96 m spire](https://www.notredamedeparis.fr/en/understand/architecture/the-spire/). Paired flying buttresses continue around the apse. |

The [Champ de Mars view](https://commons.wikimedia.org/wiki/File%3AEiffel_Tower_from_the_Champ_de_Mars_under_a_clear_blue_sky%2C_Paris.jpg) and [Montparnasse view](https://commons.wikimedia.org/wiki/File%3AEiffelMontparnasse.JPG) guided the scalloped arches, contrasting gallery edges and lighter ironwork above the second floor. The curved rib profile and upper stone ledges follow the appearance of [Notre-Dame's buttresses from the south tower](https://commons.wikimedia.org/wiki/File%3AParis_-_Notre_Dame-_buttresses.jpg).

## London

| Landmark | Geometry and references |
|---|---|
| Tower Bridge | The [bridge operator](https://www.towerbridge.org.uk/stories/top-facts-of-tower-bridge) gives the crest heights. The [walkway floor](https://www.towerbridge.org.uk/explore-inside) sits 33.5 m above the road. The [original construction account](https://www.victorianweb.org/technology/bridges/towerbridge.html) describes stiffened chains and a pair of walkways. The closed bascules carry a level road over the piers. Its model elevation of 13.5 m clears the raised terrain on the mapped pier islands. Sloping approaches continue onto both banks. |
| London Eye | The [operator](https://www.londoneye.com/about-us/history/) specifies 32 external capsules, a 120 m wheel and a 30-minute revolution. The [engineering account](https://www.ingenia.org.uk/articles/the-wheel-the-british-airways-london-eye/) describes the triangular rim, 64 chord sections, 64 spokes and cantilever support. |
| Elizabeth Tower | [Parliament](https://www.parliament.uk/about/living-heritage/building/palace/big-ben/facts-figures/) gives the 96 m height and the dial, numeral and hand dimensions. Four illuminated 7 m dials sit [55 m above ground](https://www.parliament.uk/globalassets/documents/commons-information-office/Big-Ben.pdf#page=2). Their hands follow local solar time. [Close-up photographs](https://commons.wikimedia.org/wiki/File%3ABig_Ben_Elizabeth_Tower_London_2023_01_Detail.jpg) show the blue hands, shields and arcades around the dials. |
| Palace of Westminster | The [historic listing](https://historicengland.org.uk/listing/the-list/list-entry/1226284?section=official-list-entry) and [views from Westminster Bridge](https://commons.wikimedia.org/wiki/File%3APalace_of_Westminster_and_Big_Ben_viewed_from_Westminster_Bridge.jpg) guided the Gothic river front and roofline. Parliament gives the [91.4 m Central Tower](https://www.parliament.uk/about/living-heritage/building/palace/architecture/palacestructure/towers-of-parliament/) and [98.5 m Victoria Tower with a further 22 m of flagstaff](https://www.parliament.uk/about/living-heritage/building/palace/architecture/palacestructure/victoria-tower/victoria-tower-project/). The mesh reaches 120.5 m above its own terrain datum. |
| County Hall | [Historic England](https://historicengland.org.uk/listing/the-list/list-entry/1358192?section=official-list-entry) describes the five-storey Portland stone elevation, two rows of dormers and concave 19-bay Ionic colonnade. The [west face](https://commons.wikimedia.org/wiki/File%3ALondon_Eye_and_County_Hall_%28West_Face_-_01%29.jpg) and [carriage entrance](https://commons.wikimedia.org/wiki/File%3AEntrance_to_London_Marriott_Hotel_County_Hall_Westminster_Bridge_Road.jpg) informed the returning wings and vaulted gateway. |
| The Gherkin | [Foster + Partners](https://www.fosterandpartners.com/news/steel-superstructure-starts-on-swiss-re-london-headquarters) describes the rotating floor plates and diagonal bracing. The [diameter schedule](https://www.betteraccess.org/30%20St%20Mary%20Axe%20Facts.pdf#page=1) anchors the curved profile at the base and floors 17 and 39. |
| The Shard | [Renzo Piano Building Workshop](https://www.rpbw.com/project/the-shard-london-bridge-tower) describes eight inclined façades. Offset glazed blades continue above the [244 m public gallery](https://www.the-shard.com/about/) with a staggered open crown reaching 309.6 m. |
| St Paul's Cathedral | The [cathedral map](https://www.stpauls.co.uk/explore-our-map) gives the 111 m total height. The [City of London elevation drawing](https://newsite.cityoflondon.gov.uk/assets/Services-Environment/ed-htb34-protected-views-spd.pdf#page=14) guides the stepped drum, peristyle and dome. |

The [aerial photograph of Tower Bridge](https://commons.wikimedia.org/wiki/File%3ATower_Bridge_%28aerial_view%29.jpg) shows the projecting dormers, turret placement, pale diagonal braces and masonry cutwaters. A [river view](https://commons.wikimedia.org/wiki/File%3AThe_Tower_Bridge_-_London_-_River_Thames.jpg) informed the chain colour and relative hanger thickness. The [Eye from Westminster Bridge](https://commons.wikimedia.org/wiki/File%3ALondon_Eye_viewed_from_Westminster_Bridge.jpg) shows the recessed hub and fine spokes.

### Movement and lighting

The [observation wheel](../shaders/observation_wheel.glsl) turns in world seconds before map placement. The rim and spokes rotate around a fixed hub. Each capsule shares one pivot across all its vertices, keeping its floor level. The [picking query](../src/picking.cpp) uses the [same motion](../src/observation_wheel.hpp) at the most recently mapped frame. The [west-bank photograph](https://commons.wikimedia.org/wiki/File%3ALondon_Eye_from_Westminster_Pier_-_July_2023.jpg) shows the landing stage and drive rails. The pink wheel and blue masonry follow a [May 2025 night view](https://commons.wikimedia.org/wiki/File%3ALondon_Eye_and_County_Hall_at_night_20250522.jpg). These colours vary on site.

The [flag](../src/banner.hpp) responds to wind. It uses the smaller 24 × 12 ft size recorded in [Hansard](https://api.parliament.uk/historic-hansard/written-answers/1973/mar/12/victoria-tower-flag) and the [Flag Institute's stripe proportions](https://flaginstitute.org/uk-flags/union-flag-specification/). Upper bits in the material number identify London's floodlit stone, flag and wheel. The [vertex pass](../shaders/mark.vert) restores each surface finish for shading and reflections.

## Scope and checks

The models approximate exteriors. Individual carved figures, interiors and scaffolding are omitted. Cables and mullions are thickened selectively for distant views. Roof profiles, stained glass and stone ornament are illustrative. Tower Bridge, bells and lifts stay fixed. Terrain resolution affects how much of each foundation is visible.

[European landmark tests](../tests/european_landmark_tests.cpp) check deterministic generation, heights, materials, triangle winding and normals. They probe the Paris monuments, Tower Bridge's lanes and channel, both Westminster carriage entrances, the river edge, open courts and the moving wheel. Run them with the project's [CMake dependencies](../README.md).

```sh
cmake -S . -B .build/earth/eu -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build .build/earth/eu --target european_landmark_tests
ctest --test-dir .build/earth/eu -R '^european_landmarks$' --output-on-failure
```
