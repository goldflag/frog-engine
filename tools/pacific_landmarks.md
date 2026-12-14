# Tokyo and Milan landmarks

[The models](../src/pacific_landmarks.cpp) build in metres from the terrain under each site.
The [city registry](../src/city_landmarks.hpp) supplies the map position and rotation, then starts
one named mesh for each search result. The meshes use the same materials as the other cities.
All geometry, occupied windows and planting are deterministic. Photographs served as visual
references. The models contain no photographic textures or logos.

## Placement

The building polygons in the [zoom 14 starter tiles](city_starter.py) come from
[OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via
[OpenFreeMap](https://openfreemap.org/). The survey used their dimensions and orientation in a
local east/south plane. The angle column below gives the clockwise rotation of local north.

| Site | Tile x/y | Angle | Placement check |
|---|---|---|---|
| Tokyo Tower | 14551/6452 | 34° | Four footings, FootTown and the nested square sections share one frame. |
| Tokyo Metropolitan Government Building | 14549/6451 | −11° | The north and south tower centres are about 64 m apart. The separate southern government block stays in the map layer. |
| Mode Gakuen Cocoon Tower | 14549/6451 | −3° | The centre comes from the circular atrium outline. The egg hall is 37.6 m east in the local frame. |
| NTT Docomo Yoyogi Building | 14550/6451 | −11.7° | The setbacks line up with the approximately 35 by 44 m base. |
| Allianz, Generali and PwC towers | 8608/5862 | −42.9°, 14°, 21.6° | The three towers sit on separate footprints. Lower parts of the shopping district remain. |
| UniCredit towers A, B and C | 8610/5862 | 46.6°, −25.7°, −130.2° | The three curved frontages face a common point near 45.48352° N, 9.18937° E. The spire stands on A’s rounded southeast end. |
| Bosco Verticale South and North | 8610/5862 | −9° | The 32.6 by 19.5 m and 19 by 25 m outlines describe the cores. Balconies project beyond those edges. |

After a map refresh, check the centre of each generic part in the rotated site rectangle and
its roof height against the threshold in [replaceLandmarks](../src/city_stream.cpp). The
[decoder](../src/vector_buildings.cpp) uses bounding boxes aligned to the longest wall.

## Geometry and visual references

- **Tokyo Tower.** The [engineering report, pp. 49–51](https://nehrpsearch.nist.gov/static/files/NSF/PB301064.pdf#page=56)
  places the lower platform at about 120 m and the upper one at 223 m above the base. The
  [operator](https://en.tokyotower.co.jp/plan/towerpedia/) calls the visitor levels 150 m and
  250 m and gives a 333 m tip. The model uses structural heights, with an orange and white
  lattice, a 253 m support and an 80 m mast. [Daylight](https://commons.wikimedia.org/wiki/File:Tokyo_Tower_from_Roppongi_Hills_Mori_Tower_20130814.jpg)
  and [sunset](https://commons.wikimedia.org/wiki/File:Tokyo_Tower_Sunset_Gradient_Panorama_from_Roppongi_Observation_Deck_-_Ed_Stuurman.jpg)
  views from Roppongi informed the spacing of the braces and the pools of amber light.
- **Shinjuku and Yoyogi.** Tange gives [243.4 m for Government Building No. 1](https://www.tangeweb.com/works/works_no-88/)
  and [203.65 m for the school](https://www.tangeweb.com/works/works_no-188/).
  The [design account](https://www.tangeweb.com/project/modegakuen/) explains the three wings,
  interconnected atria and neighbouring auditorium. The [Tokyo visitor guide](https://www.gotokyo.org/en/spot/117/index.html)
  locates the 15 m clock on the north face of the 240 m Yoyogi building.
- **CityLife.** The [Allianz design](https://www.archdaily.com/777083/allianz-tower-arata-isozaki-plus-andrea-maffei)
  supplies the six-storey façade modules. [CityLife](https://www.city-life.it/en/the-skyline/isozaki-tower)
  gives a 202 m tower. The model uses the [Council on Tall Buildings and Urban Habitat](https://www.skyscrapercenter.com/milan/allianz-tower/1295/)
  heights of 209.2 m at the roofline and 242 m at the tip, including the approach from street level.
  The map lists a 259 m antenna. For Generali, the [170 m shaft](https://www.city-life.it/en/the-skyline/hadid-tower)
  rises from the elevated piazza, with [44 levels](https://www.arup.com/globalassets/downloads/corporate-documents/annual-report/arup-annual-report-2018.pdf#page=53)
  and an estimated [49.6° turn](https://global.ctbuh.org/resources/papers/2848-Journal2016_IssueIII_TBIN.pdf#page=2).
  [Studio Libeskind](https://libeskind.com/work/central-tower-c/) gives the 175 m height of PwC.
  [CEAS](https://www.ceas.it/en/project/pwc-libeskind-tower/) describes the eight ribs of its 40 m crown.
- **Porta Nuova.** [UniCredit](https://www.unicredit.it/it/chi-siamo/presenza-in-italia/unicredit-in-italia/unicredit-tower.html)
  gives heights of 230, 100 and 50 m, including a 78 m open spiral on the tallest tower.
  [Pelli Clarke & Partners](https://pcparch.com/work/porta-nuova-garibaldi-and-unicredit-headquarters)
  show the piazza and its canopy. [Stefano Boeri Architetti](https://www.stefanoboeriarchitetti.net/en/project/vertical-forest/)
  describe the 110 and 76 m residential towers, their three-metre terraces and 800 trees.
  The model distributes 800 tree forms across the roofs and staggered planters, with separate shrub clusters.

## Yoyogi clock and silhouette

The stepped equipment floors, antenna frames and grey spandrels follow the [view from the garden](https://commons.wikimedia.org/wiki/File:NTT_DoCoMo_Yoyogi_Building_seen_from_Shinjuku_Gyo-en_in_Tokyo,_2019_-_844.jpg) and [street view](https://commons.wikimedia.org/wiki/File:NTT-Docomo-Yoyogi-Building-01.jpg). The [dial close-up](https://commons.wikimedia.org/wiki/File:NTT_Docomo_Yoyogi_Building_Uhr.jpg) places III on the west and IX on the east. The setbacks use an approximation of [evening illumination](https://commons.wikimedia.org/wiki/File:NTT_Docomo_Yoyogi_Building_clock_tower_at_7_pm_with_color_lighting_Shibuya_Tokyo_Japan.jpg).

To compare from [the photographer's position on the lawn](https://commons.wikimedia.org/wiki/File:Shinjuku_Gyoen_National_Garden_and_NTT_DoCoMo_Yoyogi_Building,_Tokyo,_Japan.jpg), run `./run.sh --offline --ground 35.685241666667 139.709128333 1.7 250.8 7.5 --fov 46 --utc 2019-06-16T01:25:13Z --weather clear`. Camera height, orientation and field of view are estimates.

## Limits and checks

The silhouettes and façade rhythms target an airborne view. Individual trusses, floor spacing,
glazing, balcony layouts and plants are approximations. The clock hands follow scene time. Roof aerials,
beacons and foliage can extend just above the nominal height. The design omits interiors, seasonal
light shows, signage and the centre of the plaza. Local terrain relief can obscure parts of a base.

The [Tokyo and Milan tests](../tests/pacific_landmark_tests.cpp) check the winding against
every vertex normal, the two triangle budgets, Tokyo Tower's taper and footing, the gap between
the government towers, the shared piazza centre and the offset spire.
The [world flight tests](../tests/world_flight_tests.cpp) also exercise the place registry.
After building both tests, run `ctest --test-dir .build/release -R 'world_flight|pacific_landmark' --output-on-failure`.
Review view 13 around 10, 21 and 74 seconds and view 14 around 67 and 87 seconds.
A separate view from `--at 35.69015 139.69336 286 64 -17 --fov 53` shows the school and its hall.
