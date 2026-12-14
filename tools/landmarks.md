# San Francisco landmarks

[landmarks.cpp](../src/landmarks.cpp) builds the bridges and a collection of architectural models from dimensions and geographic control points. All geometry is generated locally in C++. No network request, mesh download or asset bake is needed for these models.

The [building pack](city_buildings.md) provides the positions, footprint orientations and reported heights. The bridge approaches also follow road positions from [OpenStreetMap contributors](https://www.openstreetmap.org/copyright) via [OpenFreeMap](https://openfreemap.org/). The [Bay surface](bay_surface.md) provides the ground elevations and a check on the alignments. The models share the terrain's east, up, south coordinate frame. Their vertical origins are fixed to the current local height field.

## Model references

| Feature | Basis for the geometry |
|---|---|
| Golden Gate Bridge | The bridge district gives the [main span, side spans, deck and cable dimensions](https://www.goldengate.org/bridge/history-research/statistics-data/design-construction-stats/), [suspender spacing](https://www.goldengate.org/exhibits/hanging-the-roadway-deck/), [tower elevations](https://www.goldengate.org/assets/1/25/2025-0626-bocomm-no8-seismicpresentation.pdf) and [Art Deco styling](https://www.goldengate.org/bridge/history-research/bridge-features/color-art-deco-styling/). The suspension curve uses the [470 ft main cable sag](https://www.usni.org/magazines/proceedings/1935/april/golden-gate-and-san-francisco-bay-bridges). |
| San Francisco–Oakland Bay Bridge | The [two main spans west of Yerba Buena](https://legacy.seaonc.org/structure/bay-bridge/) use the [USGS longitudinal profile in figure D2](https://pubs.usgs.gov/circ/1987/0947/report.pdf#page=39). The [Metropolitan Transportation Commission report](https://files.mtc.ca.gov/library/pub/28860.pdf#page=21) shows the asymmetric suspension system east of the island. |
| Transamerica Pyramid | [ASCE](https://www.asce.org/publications-and-news/civil-engineering-source/article/2024/10/28/san-franciscos-iconic-transamerica-pyramid-completes-massive-renovation) describes the east and west buttresses. The model uses [NASA's window dimensions and spire diagram in figure 2-3](https://ntrs.nasa.gov/api/citations/19730005703/downloads/19730005703.pdf#page=18). |
| Salesforce Tower | The curved profile follows the [floor plate](https://salesforcetower.com/wp-content/uploads/2020/11/34th_Floor.pdf) and the taper and crown in the [California Geological Survey seminar proceedings](https://www.conservation.ca.gov/cgs/documents/program-smi/seminar/SMIP18-Proceedings.pdf#page=136). |
| 181 Fremont | The [planning submission, figures 9 and 10](https://sfplanning.s3.amazonaws.com/default/files/meetingarchive/planning_dept/commissions.sfplanning.org/cpcpackets/2007.0456EBKXV.pdf#page=104) shows alternating braces, the inclined roof and the spire. |
| Salesforce Transit Center | The [Transbay Joint Powers Authority](https://www.tjpa.org/transbay-program/building-center) describes the undulating outer walls and pedestrian bridges. The [rooftop park](https://www.tjpa.org/salesforce-transit-center/salesforce-park) sits about 21 m above the hall. |
| Coit Tower | The [National Register description](https://npgallery.nps.gov/NRHP/GetAsset/5b02a09a-bc9f-404c-b635-da88f5a1cd8b#page=41) describes the fluted shaft, arcades and open lantern. |
| Ferry Building | The hall follows the [Historic American Buildings Survey](https://tile.loc.gov/storage-services/master/pnp/habshaer/ca/ca0600/ca0641/data/ca0641data.pdf#page=7) and the clock follows the [Port of San Francisco's tower dimensions](https://www.sfport.com/media/9505/download#page=1). |
| Sutro Tower | The operator describes the [tower's height](https://explore.sutrotower.com/tour/design/elevation-and-height), [open truss legs](https://www.sutrotower.com/about) and [striping](https://www.sutrotower.com/faq). |
| Palace of Fine Arts | The [Society of Architectural Historians](https://sah-archipedia.org/buildings/CA-01-075-0036) describes the octagonal rotunda and column arrangement. |
| Alcatraz Island | National Park Service references for the [cellhouse](https://home.nps.gov/places/000/alcatraz-cellhouse.htm), [water tower](https://www.nps.gov/places/000/alcatraz-water-tower.htm) and [lighthouse](https://home.nps.gov/places/000/alcatraz-lighthouse.htm). |

For the Pacific coast see [Lands End, the Cliff House and windmills](lands_end.md). The [Bay tree inventory](bay_trees.md) supplies the palms at the Ferry Building. The clock dials use animated hands shared between the scene, reflection and shadow passes. Their time follows the simulated sky.

## San Francisco after dark

From the Embarcadero, look east at the western suspension spans. [The Bay Lights](https://illuminate.org/projects/thebaylights/) and the [lighting reference photographs](https://www.signify.com/global/case-studies/bay-lights) informed the colour, spacing and direction of the lights. Each north-facing suspender carries a separate [ribbon of emitters](../shaders/fixture.vert). The brightness varies across the bridge and over time. Reflections move with the water. Dusk, distance, fog and the viewing angle affect visibility.

The animation is original and plays on the simulated night cycle. It does not reproduce a particular installation sequence or historical schedule. The roadway lamps and beacons have their own fixtures.

## Scope and verification

Each bridge has its own elevation profile, deck cross sections and suspension geometry. Adjacent roadway panels share a cross section. Each upper road panel exposes the four curb positions, lane count and travel direction to traffic. The two-way Golden Gate deck uses a fixed center divider. Long structures are divided into spatial groups for culling. The western and eastern Bay Bridge meshes meet terrain at the Yerba Buena tunnel portals. The tunnel interior is outside the model.

At night, 829 deck lamps, suspension lights and beacons have depth-tested glows. Reflections use the same positions. Occupied office panels retain reflective glazing during the day. Window recesses are an optical approximation. The [picker](../src/picking.cpp) uses the exterior geometry for camera orbits.

The details are procedural flight-scale approximations. In particular, support dimensions, steelwork, plants, materials, clock hands and occupied windows are illustrative. The rotunda omits the outer colonnade. The roof garden has fixed planting and stylized skylights. The meshes have no building interiors, structural simulation or collision response. Moving traffic is a separate layer.

Run `ctest --test-dir .build/release -R '^landmarks$' --output-on-failure` after building. [landmark_tests.cpp](../tests/landmark_tests.cpp) checks winding, normals, material attributes, dimensions, source footprint replacements, road height at selected points and continuity at every panel joint. When refreshing the data, check the mean vertex position and height of each target outline against `replacesFootprint` and verify bridge landings against the new terrain.
