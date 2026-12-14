# New York landmarks

[Manhattan](../src/manhattan.cpp) and [Liberty Island](../src/liberty.cpp) build exterior models in metres. Their locations, local axes, heights and parcel bounds follow the starter tiles from [OpenFreeMap](https://openfreemap.org/) with data from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The photographs linked here were visual references. The meshes, material patterns and ornament are generated in code.

## Lower Manhattan and the Hudson

The [view from Jersey City](https://commons.wikimedia.org/wiki/File:Lower_Manhattan_Seen_from_Jersey_City.jpg) is the main comparison. From left to right, look for the overhanging floors of [56 Leonard](https://commons.wikimedia.org/wiki/File%3ACantilevered_glass_skyscraper_56_Leonard_Street_rises_above_Lower_Manhattan.jpg), the bowed glass at 200 West, four distinct copper roofs, the narrow upper faces of One World Trade Center and the overlapping towers to its south. An [aerial view at sunset](https://commons.wikimedia.org/wiki/File:Lower_Manhattan_looking_northeast_at_sunset.jpg) helps distinguish buildings that merge at river level.

| Area | Geometry and evidence |
| --- | --- |
| World Trade Center | The taper of [One WTC](https://commons.wikimedia.org/wiki/File%3AOne_World_Trade_Center_and_National_September_11_Memorial_North_Pool_looking_from_south.jpeg) runs between square plans rotated by 45 degrees. Its communications decks and mast bring it to approximately [541 m](https://wtc.com/work-place/1wtc/). The site includes the exposed trusses of 3 WTC, folded walls of 4 and 7 WTC, the ribs of [the Oculus](https://commons.wikimedia.org/wiki/File%3AWTC_Oculus_Exterior_052.jpg) and the backlit stone of the [performing arts centre](https://commons.wikimedia.org/wiki/File%3APerelman-Performing-Arts-Center-Street-01a.jpg). The map includes a 374 m tower at the [2 WTC site](https://wtc.com/developments/2-world-trade-center/), which has a projected 2031 completion. The model instead shows an illustrative construction site. |
| Brookfield Place | [Pelli Clarke & Partners](https://pcparch.com/work/brookfield-place) and the [riverfront photograph](https://commons.wikimedia.org/wiki/File%3AWorld_Financial_Center_skyline_1.jpg) informed the barrel vault of the Winter Garden and the stepped granite and glass façades. The roof profiles include a truncated pyramid, dome, pyramid and stepped cap. |
| Battery Park City | The [Conrad](https://commons.wikimedia.org/wiki/File%3AConrad_New_York_Downtown.jpg), Riverhouse, The Solaire and 300 Vesey Street interrupt the office blocks with contrasting masonry, window bands and setbacks. |
| Financial District | Stepped masonry, vertical piers and roof ornaments differentiate [40 Wall Street](https://commons.wikimedia.org/wiki/File%3A40_Wall_Street.jpg), [70 Pine Street](https://commons.wikimedia.org/wiki/File%3A70_Pine_Street.jpg), [Woolworth](https://commons.wikimedia.org/wiki/File%3AWoolworthCityHall.jpg), 20 Exchange Place and 30 Park Place. Several source towers lack their lower floors. Their models extend down to the terrain. |
| Pier 34 | The isolated structure in the Hudson is part of the Holland Tunnel. Two walks connect the [ventilation tower](https://commons.wikimedia.org/wiki/File%3AHudson_River_Park_td_%282018-06-09%29_20_-_Holland_Tunnel_Pier_34.jpg) to Hudson River Park. The mesh follows the river datum. |

## Midtown

The [view north from One World Observatory](https://commons.wikimedia.org/wiki/File%3AMidtown_Manhattan_skyline_from_the_One_World_Observatory%2C_New_York_City.jpg) shows how the pale, ribbed older buildings stand out against the glass towers.

| Area | Geometry and evidence |
| --- | --- |
| Midtown East | Setbacks, metallic surrounds and antenna sections on the [Empire State Building](https://commons.wikimedia.org/wiki/File%3AEmpire_State_Building%2C_New_York%2C_NY.jpg), seven steel arches and triangular windows on the [Chrysler Building](https://commons.wikimedia.org/wiki/File%3AChrysler_Building_2_Spitze_Detail.JPG), four oblique crowns on [One Vanderbilt](https://www.kpf.com/project/one-vanderbilt) above its [glazed observation deck](https://commons.wikimedia.org/wiki/File%3ASUMMIT_One_Vanderbilt.jpg), and deep bronze trusses at [270 Park](https://commons.wikimedia.org/wiki/File%3A270_Park_Avenue_2025.jpg). |
| Central Park South | [432 Park](https://commons.wikimedia.org/wiki/File%3A432_Park_Ave_New_York.jpg) has a six-bay square grid interrupted by pairs of open mechanical floors. [111 West 57th](https://commons.wikimedia.org/wiki/File%3A111_West_57th_Street_from_Central_Park_%28May_2023%29.jpg) carries a straight north wall and steps back to the south. Central Park Tower has a cantilevered wing and a lit crown. |
| West Side | The inclined faces and offset mast of [One Bryant Park](https://commons.wikimedia.org/wiki/File%3ABank_of_America_Tower_at_One_Bryant_Park%2C_Manhattan.jpg) contrast with the paired roof planes of [10 and 30 Hudson Yards](https://commons.wikimedia.org/wiki/File%3A10%26_30_Hudson_Yards.jpg). The [Edge deck](https://commons.wikimedia.org/wiki/File%3AEdge_from_One_Vanderbilt_New_York_2022.jpg) projects over the avenue below. |

## Liberty Island

[National Park Service measurements](https://www.nps.gov/stli/learn/historyculture/statue-statistics.htm) anchor the 46.94 m pedestal height, 92.99 m torch tip and 7.19 by 4.14 m tablet. The [front elevation](https://commons.wikimedia.org/wiki/File%3AFront_view_of_Statue_of_Liberty_with_pedestal_and_base_2024.jpg) and [view from behind](https://commons.wikimedia.org/wiki/File%3ALiberty-from-behind-2024.jpg) informed the pose, hanging robe and raised arm. The skin uses shared vertices with smooth normals across the folds. Sharp seams and solid stone retain separate face normals. [Fort Wood](https://www.nps.gov/places/000/fort-wood.htm) forms the eleven-point base.

## Rendering and checks

The [city stream](../src/city_stream.cpp) suppresses map fragments within each replacement parcel. A lower height threshold preserves shared podiums where appropriate. The [landmark material shader](../shaders/landmark_panels.glsl) uses local metres so courses line up across neighbouring faces. It filters the floor bands separately when narrow windows become too small to resolve. Illumination, weather and glass reflections come from the same scene as the surrounding streets.

The [Manhattan tests](../tests/manhattan_tests.cpp) check mesh winding, picking, parcel boundaries, the camera path and the triangle budget. Run them with `ctest --test-dir .build/release -R '^manhattan$' --output-on-failure` after building the test target.

To compare with the Jersey City photograph, pass this camera sequence to `--cameras`.

```csv
lat_deg,lon_deg,height_m,reference,yaw_deg,pitch_deg,vfov_deg,hour,world_s,weather
40.7146,-74.0325,3,agl,96.4,8.6,47.2,15.1,0,overcast
```

These are flight-scale approximations. The camera match is estimated. Exterior finishes, floor plans, sculpture, lighting and construction details are illustrative. The surrounding blocks and island ground cover still depend on the streamed data. Buildings and cranes in older photographs can differ from the present skyline.
