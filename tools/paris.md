# Paris from the Seine

[Twenty sites](../src/paris.cpp) follow the river from the exhibition halls to the Louvre. They use the regular city sight registry, pose, selection and sun clock. The longer wings have separate bounds so the camera can see through and around the courts. Their shells, roofs, arcades, railings and ornament are generated in metres.

## Visit

Run from the repository root with the Paris vector pages installed. View 12 follows the Seine at golden hour. The four fixed positions show the Cour Napoléon, the footbridge to the Institut de France, the south side of Les Invalides and the Grand Palais beyond Pont Alexandre III.

```sh
./run.sh --offline --view 12 --time 55
./run.sh --offline --at 48.86152155 2.33356029 40.473 111.6 5.4 --fov 30.5 --hour 14 --weather fair
./run.sh --offline --at 48.85900936 2.33785468 37.78 198.44 -7.2 --fov 41 --hour 5.85 --weather clear
./run.sh --offline --at 48.85393317 2.31241481 42.35 4.34 17.6 --fov 49.9 --hour 12.4 --weather fair
./run.sh --offline --at 48.86333589 2.31332731 40.38 349.34 3.1 --fov 24.7 --hour 14 --weather fair
```

## What to compare

Photographs on Wikimedia Commons guided the proportions, silhouettes, spacing and finishes. All photographs remain external. The ground plan uses the [vector pages and their attribution](vector_tiles.md#source-and-attribution), including data from [© OpenStreetMap contributors](https://www.openstreetmap.org/copyright) under ODbL.

| Area | Architectural references | Photographic checks |
| --- | --- | --- |
| Louvre | The [clock pavilion](https://presse.louvre.fr/le-pavillon-de-lhorloge/?lang=fr) separates the main court from the Cour Carrée. The [Marly and Puget roofs](https://www.louvre.fr/decouvrir/le-palais/lumiere-sur-la-sculpture) and [Visconti canopy](https://musee.louvre.fr/en/explore/the-palace/an-introduction-to-islamic-art) break up the roofscape. | [Main axis](https://commons.wikimedia.org/wiki/File:Cour_Napol%C3%A9on_and_Louvre_Pyramid_on_a_sunny_day%2C_Paris.jpg), [roof plan](https://commons.wikimedia.org/wiki/File:Palais_du_Louvre_-_Paris.jpg), [Sully](https://commons.wikimedia.org/wiki/File:Pavillon_de_l%27Horloge_%28Palais_du_Louvre%29_1.jpg), [east colonnade](https://commons.wikimedia.org/wiki/File:La_colonnade_du_Louvre_%C3%A0_Paris.jpg) |
| Carrousel | The [three-bay arch](https://www.louvre.fr/decouvrir/vie-du-musee/restauration-de-l-arc-de-triomphe-du-carrousel) and [garden](https://www.louvre.fr/decouvrir/le-palais/un-jardin-au-coeur-du-louvre) frame the palace axis. | [Oblique view](https://commons.wikimedia.org/wiki/File:Front_right_view_of_the_Arc_de_Triomphe_du_Carrousel%2C_Paris_001.jpg) |
| Musée d’Orsay | The [Laloux elevation](https://www.musee-orsay.fr/fr/oeuvres/gare-dorsay-facade-sur-le-quai-68209) sets out the arcade, two clocks and high station roof. | [Quai](https://commons.wikimedia.org/wiki/File:MuseeDOrsay.jpg), [clock detail](https://commons.wikimedia.org/wiki/File:Fa%C3%A7ade_et_horloge_du_Mus%C3%A9e_d%27Orsay.JPG) |
| Pont des Arts | The [seven-span bridge](https://www.afgc.asso.fr/history-heritage/passerelle-des-arts-a-paris/) carries five parallel girders under a timber deck. The [44 m dome](https://www.institutdefrance.fr/wp-content/uploads/2026/01/Brochure-Institut-de-France.pdf#page=6) of the Institut rises behind the seating. | [From the bank](https://commons.wikimedia.org/wiki/File:Le_pont_des_Arts_entre_l%27Institut_de_France_et_le_palais_du_Louvre.jpg), [toward the Institut](https://commons.wikimedia.org/wiki/File:Pont_des_Arts_looking_towards_Institut_de_France%2C_Paris.jpg) |
| Les Invalides | The [107 m dome](https://www.musee-armee.fr/collections/ressources/ressources-a-telecharger/le-dome-des-invalides.html) is visible from the [102 × 64 m courtyard](https://www.musee-armee.fr/en/your-visit/museum-spaces/main-courtyard.html). | [South front](https://commons.wikimedia.org/wiki/File:South_facade_of_D%C3%B4me_des_Invalides.jpg), [lantern](https://commons.wikimedia.org/wiki/File:D%C3%B4me_des_Invalides%2C_South_View_140201_1.jpg), [court](https://commons.wikimedia.org/wiki/File:Cour_d%27honneur_des_Invalides_001.jpg), [north entrance](https://commons.wikimedia.org/wiki/File:Paris_-_Les_Invalides_-_Fa%C3%A7ade_nord_-_008.jpg) |
| Grand Palais | The [35 m glass nave and 45 m crossing](https://www.grandpalais.fr/fr/media/document/brochure-location-des-espaces-2026#page=8) join the [Palais d’Antin](https://www.grandpalais.fr/fr/media/document/brochure-location-des-espaces-2026#page=17) to the west. | [Aerial](https://commons.wikimedia.org/wiki/File:GD-FR-Paris-Grand_Palais.jpg), [river](https://commons.wikimedia.org/wiki/File:Pont_Alexandre-III_and_the_Grand_Palais.JPG), [east](https://commons.wikimedia.org/wiki/File:Paris_Grand_Palais_east_facade.jpg), [west](https://commons.wikimedia.org/wiki/File:Palais_de_la_d%C3%A9couverte%2C_avenue_Franklin-Delano-Roosevelt%2C_Paris_8e_1.jpg) |
| Petit Palais | A high gilded entrance opens toward a [semicircular peristyle](https://www.petitpalais.paris.fr/explorer/le-petit-palais/la-restauration-du-peristyle) and garden. | [Gateway](https://commons.wikimedia.org/wiki/File:Gate_Petit_Palais_Paris.jpg) |
| Place de la Concorde | The [23 m obelisk shaft](https://www.culture.gouv.fr/regions/drac-ile-de-france/actualites/actualite-a-la-une/L-Obelisque-de-Louxor-fait-peau-neuve?switchTo=eng-GB) and [Hittorff fountains](https://cdn.paris.fr/paris/2024/04/08/expertise-patrimoniale-place-de-la-concorde_mars-2024-vf-K6Nx.pdf#page=15) align with [Gabriel’s paired façades](https://www.hotel-de-la-marine.paris/decouvrir/la-place-de-la-concorde/l-histoire-de-la-place-de-la-concorde) and the [Palais Bourbon portico](https://www.assemblee-nationale.fr/dyn/histoire-et-patrimoine/consulat-et-premier-empire/la-nouvelle-facade-du-palais-bourbon). | [Fountains](https://commons.wikimedia.org/wiki/File:Obelisk_and_fountain_in_Place_de_la_Concorde%2C_Paris.JPG), [Hôtel de la Marine](https://commons.wikimedia.org/wiki/File:H%C3%B4tel_de_la_Marine.jpg), [Crillon](https://commons.wikimedia.org/wiki/File:H%C3%B4tel_Crillon.jpg), [Palais Bourbon](https://commons.wikimedia.org/wiki/File:Paris_le_Palais_Bourbon_au_Pont_de_la_Concorde.jpg) |

## Ground and checks

The bridge sits at the Seine datum. Its two [ferry lanes](../src/ferries.cpp) cross at the arches on either side of the central span. The four ornamental pools stand at their respective plaza grades. Before the [city stream](../src/city_stream.cpp) builds shore masks, `fitParisCourts` clears river pixels there and removes automatic trees from the low hedge circle around the Pyramide Inversée.

[Paris tests](../tests/paris_tests.cpp) check deterministic meshes, material and height bounds, sight registration and selection, open passageways, ground masks, the scripted flyover and clearance for both directions of ferry travel. The geometry totals 448,008 triangles and about 36.5 MiB of vertex and index data.

```sh
cmake --build .build/release --target paris_tests
ctest --test-dir .build/release --output-on-failure -R '^paris$'
```

Treat the sites as visual reconstructions. Roof heights, footprints and openings are approximate. Reliefs, statuary, flags, fountain jets and glass use simplified geometry. The site models have no full interiors or survey-grade collision surfaces.
