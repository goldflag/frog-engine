# Bridges over the Seine, Thames and Sumida

[The seven crossings](../src/crossings.cpp) each use one named mesh and the same world-space
materials as the [city landmarks](../src/city_landmarks.hpp). The local origin is at river level.
The Seine uses the [Paris fleet's elevation](../src/ferries.hpp) of 28.5 m above sea level. The
central London and Tokyo reaches use the tidal datum at zero. The [city stream](../src/city_stream.cpp)
replaces overlapping generated spans when decoding each vector page.

## Map placement

The road axes, deck polygons, pier islands and shorelines come from the
[zoom 14 starter tiles](vector_tiles.md#source-and-attribution) of [OpenFreeMap](https://openfreemap.org/),
using [OpenMapTiles](https://openmaptiles.org/) and data from
[OpenStreetMap contributors](https://www.openstreetmap.org/copyright). Bearings are clockwise
from north to local −Z. The road crown column is the centre of the model roadway in metres
above the local water surface. The landings meet the [corrected terrain](urban_relief.py) stored
in `grade.bin` where available. Using raw rooftop or bridge-deck returns here can leave a step
of several metres at the end of a road.

| Search name | Tile x/y | Bearing | Road crown | Registration check |
|---|---|---:|---:|---|
| Pont d'Iena | 8296/5636 | −45.90° | 9.56 | The middle opening lies on the two lanes of the Seine excursion boats. |
| Pont Alexandre III | 8297/5636 | 4.38° | 10.21 | The four 17 m pylon footprints are staggered where the crossing meets each bank. |
| Pont de l'Alma | 8296/5636 | −3.60° | 10.10 | The short span is on the right bank. The Zouave stands on the upstream nose. |
| Westminster Bridge | 8186/5448 | 92.50° | 11.04 | The six granite pier centres follow the breaks in the Thames polygon. |
| Chuo Ohashi | 14553/6452 | −19.20° | 10.31 | A curved centreline follows the paired roadways and broadens at the off-centre tower. |
| Eitai Bridge | 14553/6451 | 104.80° | 7.82 | The arch ribs sit between carriageway and footpaths. |
| Pont de Bir-Hakeim | 8296/5636 | −33.00° | 9.29 | The two three-span bridges meet over Île aux Cygnes. The railway continues past both road abutments. |

The exclusion tests use each generated span's midpoint. Both long rail lines at Bir-Hakeim have
to fall within the same rectangle, including the line whose midpoint is about 204 m along the
bridge axis. A minimum replacement height keeps the low station structures on the adjoining
street. The elevated railway model covers the bridge and its approaches only.

## Engineering and photographic references

### Paris

- **Pont d’Iéna.** The [historical description](https://cosmovisions.com/monuParisPontIena.htm)
  gives five circular segments of 28 m chord and 3.30 m rise, separated by 3 m piers. The
  [City of Paris](https://www.paris.fr/pages/lifting-reussi-pour-les-cavaliers-du-pont-d-iena-27479)
  describes the widening to 35 m and the diagonal placement of the four stone horse groups.
  [River views](https://paris1900.lartnouveau.com/ponts/pont_d_iena.htm) guided the ashlar,
  circular cutwaters, corbels and spread-wing eagle reliefs.
- **Pont Alexandre III.** The [French civil engineering association](https://www.afgc.asso.fr/history-heritage/pont-alexandre-iii-a-paris/)
  gives a 160 × 40 m crossing with 15 cast steel ribs, a 107 m structural span, a rise of
  1/17 and four 17 m pylons crowned by gilded groups. The [view from Concorde](https://commons.wikimedia.org/wiki/File:Pont_Alexandre_III_depuis_pont_de_la_Concorde_Paris.jpg)
  shows the relative height of the groups. The [lighting history](https://mege-paris.org/2021/02/18/le-pont-alexandre-iii/)
  and [riverside photograph](https://commons.wikimedia.org/wiki/File:Pont_Alexandre_III,_Paris,_France.jpg)
  guided the 32 bronze candelabra and festoons. At the crown, paired figures frame a gold
  cartouche inspired by the [Nymphs of the Neva](https://commons.wikimedia.org/wiki/File:Nymphes_de_la_Neva_sur_le_Pont_Alexandre_III.JPG).
- **Pont de l’Alma.** The [1974 bridge](https://www.afgc.asso.fr/history-heritage/pont-de-lalma-a-paris/)
  is 142.5 m long and 42 m wide. Its two independent halves carry four welded box girders over
  spans of 31.5 and 110 m. A [view from the Seine](https://commons.wikimedia.org/wiki/File:Pont_de_l%27Alma,_Paris_5_December_2016.jpg)
  informed the sea-green fascia and the changing girder depth. The [Zouave](https://commons.wikimedia.org/wiki/File:Paris-zouave-pont-de-l-alma.jpg)
  is a simplified stone figure on its own stepped base.
- **Pont de Bir-Hakeim.** The [section and spans](https://www.afgc.asso.fr/history-heritage/pont-de-bir-hakeim-a-paris/)
  give a 24.7 m lower deck, an 8.7 m promenade and a 7.3 m Métro deck on paired columns at 6 m
  intervals. The span groups measure 30, 54, 30 m and 24, 42, 24 m. The [listed portico](https://pop.culture.gouv.fr/notice/merimee/PA00086658)
  and a [photograph of Line 6](https://commons.wikimedia.org/wiki/File:Paris_M%C3%A9tro_Ligne_6_crossing_the_Pont_de_Bir-Hakeim_20140410_1.jpg)
  informed the central stone arches, overhead lights and lattice rails. A bronze rider marks
  the [Belvédère Susan-Travers](https://a06-v7.apps.paris.fr/a06/jsp/site/plugins/odjcp/DoDownload.jsp?id_entite=61084&id_type_entite=6#page=2)
  at the upstream tip of the island.

### London

The [Historic England listing reproduced by HistoricBridges](https://historicbridges.org/bridges/browser/?bridgebrowser=unitedkingdom%2Fwestminsterbridge%2F)
describes Westminster Bridge's seven cast-iron arches, grey granite piers, pierced Gothic panels,
shields and triple lanterns. [Curiosities of London](https://upload.wikimedia.org/wikipedia/commons/c/c4/Curiosities_of_London-_Exhibiting_the_Most_Rare_and_Remarkable_Objects_of_..._%28IA_curiositieslond00timbgoog%29.pdf#page=87)
gives seven ribs per arch and a 120 ft centre opening. The model follows the mapped pier spacing
on a 250 × 26 m deck. The [palace view](https://commons.wikimedia.org/wiki/File:Westminster_Bridge_and_Palace_of_Westminster.jpg),
[spandrel detail](https://commons.wikimedia.org/wiki/File:Westminster_Bridge_%28detail%29.jpg)
and [Tudor lanterns](https://commons.wikimedia.org/wiki/File:London_-_Lanterns_on_Westminster_Bridge.jpg)
show the pale green enamel, darker mouldings and gilded tips.

### Tokyo

- **Chūō Ōhashi.** The [Tokyo bridge survey](https://to-gisi.com/magazine/45/doc03.pdf#page=3)
  records four fans of eight cables. The mapped pier is about one-third of the way from
  Shinkawa. [Road and river photographs](https://www.douroweb.jp/region13021/p463b_chuuouoohashi.html)
  give the 210.7 × 25 m envelope and show the curved roadway, helmet crest, cable sockets
  and bronze figure above the upstream pier. The
  [oblique view](https://commons.wikimedia.org/wiki/File:Sumida_river04s2100.jpg)
  guided the model's estimated 69 m fork above the deck.
- **Eitai Bridge.** [Japan's Agency for Cultural Affairs](https://kunishitei.bunka.go.jp/heritage/detail/102/00004182)
  describes a 184.7 × 25.6 m bridge, a parabolic tied arch of span 100.6 m, a rise of 1/7,
  double K bracing and Warren portals. The [engineering survey](https://www.kougiken.jp/04_seika/pdfsystem/55_koukyou/55_3.pdf#page=49)
  gives 18 m between the main ribs. The [river and road photographs](https://www.jbec.or.jp/photoarchives/13_eitaibashi/),
  [approach view](https://commons.wikimedia.org/wiki/File:Eitaibashi2.JPG)
  and [night view](https://commons.wikimedia.org/wiki/File:EitaiBridge_NightView.jpg) guided the
  pale blue plates, vertical hangers and blue edge lighting.

The [Japanese river survey, table 5.1.1](https://nippon.zaidan.info/seikabutsu/2003/00033/contents/0024.htm)
lists girder elevations of 8.5 m at Chūō and 5.5 m at Eitai, relative to the local A.P. datum.
The two model decks reflect this difference. The game uses a fixed water surface and simplified
girder profiles, so the table and the simulated clearances use different reference levels.

## Scope and checks

The models are static exterior approximations for a flight camera. The colours, castings, reliefs,
cabling, road grades, lights and approaches are illustrative. Reference photographs stay outside
the game. Changes to these models can be checked in the [world flight test](../tests/world_flight_tests.cpp)
and by viewing the bridges along the rivers at low altitude.

A local geometry check sampled [river traffic](ferries.md) every quarter second for 30 simulated
minutes. A 5 cm grid recorded the lowest bridge surface over each sampled vessel vertex above
the waterline. The check excluded wake geometry. The smallest sampled vertical gaps were 1.07 m at Iéna, 2.10 m at Alexandre III,
1.69 m at Alma, 1.62 m at Westminster and 3.24 m at Chūō Ōhashi. Eitai and Bir-Hakeim lie beyond
the current ferry circuits. These values describe the simulated routes and water levels only.
