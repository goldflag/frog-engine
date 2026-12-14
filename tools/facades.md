# Street-level building detail

[FacadeDetails](../src/facade_details.cpp) adds geometry to nearby [streamed buildings](vector_tiles.md) and the [San Francisco survey](city_buildings.md). The renderer estimates architecture and shop uses from the mapped footprints, street layout and available heights. Signs describe invented businesses. The exterior photographs on this page guide proportions and materials. The optional [interior pack](rooms.md) has separate CC0 sources.

## Streamed frontages

A wall starts at the same footprint vertex as [city.vert](../shaders/city.vert). The local horizontal axis follows the edge, and its outward direction in east/south coordinates is `(t.z, -t.x)`. Longer edges split at mullions so each shop occupies whole bays. [Regional materials and roof sections](../src/regions.hpp) set the character of a building. Subtracting `architecture::roofRise` from the mapped cap places the eaves, including on gabled and sloping roofs. The floor pitch and sill heights follow the openings in [objects.frag](../shaders/objects.frag). A window grid change should be checked against `Layout` and `Front`.

Each nearby street segment and building outline enters a neighbourhood grid shared across the active pages. A clearance test rejects shared walls, internal courtyard cuts and blocked frontages. An internal shop division needs clearance for the full width of both cornices. Where ground-based parts share the same exterior face, the taller one takes precedence. Narrow alleys allow less than half the available space on either side. The street test uses the packed carriageway width with 33 cm of clearance on all sides, including at cross streets. Rail, airport and motorway edges cannot create storefronts. A chimney also needs an enclosing roof and space outside the mechanical equipment.

| Area | Visible cues and photographic references |
| --- | --- |
| Paris | Open ironwork, projecting stone brackets, window guards, flower boxes, café chairs and deep awnings. [Brasserie de la Bourse](https://commons.wikimedia.org/wiki/File%3ABrasserie_de_la_Bourse%2C_27_Rue_Jean-Jacques_Rousseau%2C_75001_Paris%2C_October_2016.jpg), [Le Montaigne](https://commons.wikimedia.org/wiki/File%3ALe_Montaigne.jpg), [31 boulevard Haussmann by Thomon](https://commons.wikimedia.org/wiki/File%3A31_boulevard_Haussmann.jpg), [the boulevard by Polymagou](https://commons.wikimedia.org/wiki/File%3ABoulevard_Haussmann%2C_Paris_8e_1.jpg) and [Rue de Rome corner by Florian Pépellin](https://commons.wikimedia.org/wiki/File%3AAngle_Boulevard_Haussmann-Rue_de_Rome_%C3%A0_Paris_%28septembre_2023%29.jpg). |
| London | Arched shop windows, bronze fanlights, gilded lettering, sash surrounds, stone lintels and chimney pots. [Regent Street arcade](https://commons.wikimedia.org/wiki/File%3ARegent_street_facade.jpg), [window displays](https://commons.wikimedia.org/wiki/File%3AKarl_Lagerfeld%2C_London.jpg), [Regent Street by Grant Cherrington](https://commons.wikimedia.org/wiki/File%3ARegent_Street_In_The_Rain.jpg), [street in the rain by Anjana Menon](https://commons.wikimedia.org/wiki/File%3ALondon_street_in_the_rain_%28Unsplash%29.jpg) and [Rainy London by DncnH](https://commons.wikimedia.org/wiki/File%3ARainy_London_%288374154876%29.jpg). |
| New York | Cast-iron piers and stair flights on shorter masonry buildings, thin fins on towers and stacked displays near Times Square. [Greene Street](https://commons.wikimedia.org/wiki/File%3A8-34_Greene_Street.jpg), [SoHo façades](https://commons.wikimedia.org/wiki/File%3ACast_Iron_Buildings_-_SoHo_Historic_District.jpg), [SoHo fire escape attributed to Savraj](https://commons.wikimedia.org/wiki/File%3AFire_Escape_SoHo.jpg), [West 10th Street by Spencer Means](https://commons.wikimedia.org/wiki/File%3AFire_escape%2C_West_10th_Street%2C_Greenwich_Village%2C_NYC.jpg), [One Vanderbilt by Daniel Case](https://commons.wikimedia.org/wiki/File%3AOne_Vanderbilt_from_across_the_street.jpg), [Broadway by Jim.henderson](https://commons.wikimedia.org/wiki/File%3ATSq_Bwy_pedestrianized_jeh.jpg) and [Times Square traffic by shankar s.](https://commons.wikimedia.org/wiki/File%3ATimes_Square_traffic.jpg). |
| Tokyo | Projecting signs in katakana, stacked panels, apartment partitions and condensers. The [lanterns in Shinjuku by Stephen Kelly](https://commons.wikimedia.org/wiki/File:Shinjuku_Restaurant_and_Street_Scene_%2853416971319%29.jpg) and [window display by nagi usano](https://commons.wikimedia.org/wiki/File:%E3%83%AC%E3%82%B9%E3%83%88%E3%83%A9%E3%83%B3_%E3%82%A2%E3%82%AB%E3%82%B7%E3%82%A2_%E6%96%B0%E5%AE%BF_Shinjuku_%2855585358086%29.jpg) informed the proportions of selected restaurant entrances. [Apartment balconies](https://commons.wikimedia.org/wiki/File%3ATokyo_apartment.jpg), [Tatsumi housing](https://commons.wikimedia.org/wiki/File%3AToei_Tatsumi_danchi_tdr.jpg) and [Akihabara Signs by Shiny Things](https://commons.wikimedia.org/wiki/File%3AAkihabara_Signs.jpg). |
| Milan | Louvered shutters, compact balconies and projecting sills. [Apartment near the Duomo](https://commons.wikimedia.org/wiki/File%3AApartment_building_near_the_Duomo_in_Milan.jpg) and [courtyard houses](https://commons.wikimedia.org/wiki/File%3AScorcio_delle_case_in_centro_a_Milano.jpg). |
| Bernese Alps | Deep stained timber galleries with supporting beams, paired shutters and planted rails. [Swiss chalet](https://commons.wikimedia.org/wiki/File%3ASwiss_chalet.jpg) and [traditional chalets](https://commons.wikimedia.org/wiki/File%3ATraditional_Swiss_Chalets.jpg). |
| Coastal California | Splayed upper bays and tiered trim on streamed residential footprints. [Row of Victorian houses by Tobias Kleinlercher](https://commons.wikimedia.org/wiki/File%3ARow_of_Victorian_houses_in_San_Francisco.JPG). |

## San Francisco streets

The baked Bay chart works offline, including with streaming disabled. At upload, the renderer keeps the footprint rings, wall heights and spatial groups needed for close drawing. The [street sampler](../src/bay_fronts.hpp) retains occupied patches of the same [BC5 road raster](landcover.md) that the ground shader uses. It decodes both endpoint modes and interpolates signed kerb distance and half-width at the original 3 m pixel centres. An absent map yields zero road width. The CPU uses no GPU readback or additional data file.

For each exposed wall, the renderer measures clearance at the wall and at its proposed outer edge. It checks for an unobstructed road in front, rejects service drives and gives a corner house one main entrance. The commercial flag from FB03 and approximate axes of shopping streets from [SF Planning’s zoning districts](https://data.sf.gov/d/3i4a-hu95) help place shops. A wall must face the actual road along the corridor. Zoning is a use hint, and many of the source records have no explicit building class.

* [Haight Street](https://commons.wikimedia.org/wiki/File:Haight_Victorians.jpg) and [Steiner near Page](https://commons.wikimedia.org/wiki/File:Steiner_Victorians.jpg) by Jim Heaphy informed the narrow entries, steps, basement garages and painted weatherboards. The upper floors use canted bays with separate sills, sash frames and cornices, informed by [Pacific Heights by Louis H. G.](https://commons.wikimedia.org/wiki/File:Victorian_bay_windows,_Pacific_Heights,_San_Francisco.jpg).
* The [Alamo Square landmark](alamo.md) replaces eight matching building shells on the reference chart. Other residential blocks can use [assessor era and framing estimates](alamo.md#citywide-housing-data) to select timber ornament and wall colours. If a survey match is unavailable the district and footprint still guide the choice.
* [530 Valencia](https://commons.wikimedia.org/wiki/File:530_Valencia_Street,_San_Francisco.JPG) and [974 Valencia](https://commons.wikimedia.org/wiki/File:974_Valencia_St.,_San_Francisco.jpg) by Dreamyshade show how separate upstairs bays sit over a continuous glazed ground floor. The renderer fits the display widths to each tenant and samples the street height at the door.

Stair feet, landings and both outer corners of a garage apron sample the [6 m elevation grid](bay_surface.md). The entry stays level while the rail follows the measured stair pitch. At steep breaks in grade, the coarse ground model can still bury part of a threshold or leave a visible gap. The street test can also miss a narrow shopfront beside a driveway or a highly fragmented lot.

## Entrance details

A threshold on a streamed wall follows the difference between the terrain at the door and the terrain at the building centre, within the available ground-floor height. The neighbouring panes move with the entrance. A generous pavement lets them project 144 mm ahead of the doors. Deep reveals, raised timber panels, sill rails and exposed pull handles are separate geometry. A narrow frontage keeps the glass flush.

Selected cafés in Paris and Italy get a menu, a wall lamp and, on broad level pavements, tables with cane chairs. A clearance test checks measured distances to roads and footpaths. A second test checks the grade under each setting. The tables occupy the side bays, leaving the entrance clear. Selected Japanese restaurants have split noren curtains and ribbed paper lanterns. The vertex shader reuses box triangles for each section of the shades and for the curved backs of chairs.

## Rendering and checks

Each [instance](../src/facade_details.hpp) takes 48 bytes. Streamed positions use tile metres and height relative to the parent foundation. The [vertex shader](../shaders/facade.vert) reads the same foundation word and page fade as the building, including in the shadow pass. Bay instances use absolute chart coordinates, height above sea level and the district’s building index. The shader reuses a box’s twelve triangles for open balusters, stair rails, sloping aprons, gables and clusters of leaves. It also splays the bay windows and their trim.

The [material shader](../shaders/facade.frag) uses the low four sign seed bits to choose a word. Bits 24–27 carry the region on printed signs. Bits 29 and 30 select vertical lettering and a [video display](../shaders/billboards.glsl). Latin letters use the existing instrument font. Katakana uses original strokes drawn on a 16 by 16 grid.

Shop windows and glazed doors share one room. The shader intersects a view ray with the walls, ceiling, floor and a separate display plane. The [shop vocabulary and display table](../src/shop_signs.hpp) select the merchandise behind each sign. The [room pack](rooms.md) adds photographed interiors and original display models. Without the pack, the shader draws shelves, café tables, merchandise on plinths or a reception desk. [Glazing](../shaders/glazing.glsl) shares the parent buildings’ cloud reflections and chooses the local skyline field for each chart. Reflected buildings and the lit interior contribute at different strengths with viewing angle and daylight. These interiors end at the glass and cannot be entered.

| Glass seed bits | Meaning |
| --- | --- |
| 0–7 | Full bay pitch in 64ths of a metre |
| 8–12 | Main display model |
| 13–15 | Entrance bay |
| 16–18, 19–21 | Bay index and number of bays |
| 22–23 | Background selection |
| 24–28 | Floor pitch above 2 m in eighths of a metre |
| 29 | Shade under a canopy or awning |
| 30, 31 | Arched display and panelled residential door |

On display glass, the high byte of the paint word can carry gilded lettering. Its upper nibble gives the region and its lower nibble the name within that region. The other 24 bits remain the frame colour.

The instance pass runs in the baked Bay chart and on nearby zoom 14 pages. A 40 m move, a chart rebase or a relevant page replacement refreshes the index. The view selects ordinary frontages within 215 m and reduces detail with projected size. On alternate charts where the landmark does not replace the six source lots, a low flyby of Alamo Square can keep one coarser copy of the matching fronts together beyond 94 m. Its group limit varies from 410 to 920 m with the projected size, so individual attic gables stay together across the street-detail boundary. A full instance buffer ends the pass at the last complete frontage or roof assembly. On unusually dense or complex vector pages, the budget can leave some walls with the underlying shader treatment alone. A steep hillside or incomplete terrain coverage can exceed the threshold adjustment.

[Offline fixtures](../tests/facade_tests.cpp) cover alignment, a quarter-turn, kerb distances, party walls, co-located parts, stair connectivity, shop glazing, menu and seating clearances, display assignments, lantern and curtain heights, regional details, gabled and sloping roofs, page fade, eviction, anchor changes and dense streets. The Bay fixtures also cover both BC5 endpoint modes, street orientation, raised volumes, stair and driveway grades, commercial flags, missing data, the six-house flyby and chart transitions. In a build with tests enabled, run

```sh
cmake --build .build/release --target facade_tests
ctest --test-dir .build/release -R '^facade_details$' --output-on-failure
```
