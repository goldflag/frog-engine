# Manhattan buildings and street trees

`data/manhattan-survey.bin` is an optional local supplement to the regular city vectors.
It contains the 2014 outlines of 42,108 buildings checked against a newer footprint register,
including 25,335 with multiple roof levels. Dedicated landmarks retain their own geometry.
The regular map supplies new construction and unmatched sites. The layer also records 62,409
street tree candidates. The decoder rejects trees in conflict with the current map.

## Rebuild or verify

Run at the project root with [uv](https://docs.astral.sh/uv/) and curl available.
The script pins its Python packages. The reference build used Python 3.12 on macOS.

```sh
uv run --python 3.12 tools/manhattan_survey.py
uv run --python 3.12 tools/manhattan_survey.py --offline --verify
```

The first command downloads the City’s multipatch archive and the Manhattan subset of
the tree census into `.build/manhattan_survey/` and checks their SHA-256 digests.
Allow about 260 MB for those two inputs. The ordinary bake uses
[manhattan_eras.txt](manhattan_eras.txt), a compact, frozen land-use and construction-period
table keyed by the survey record order. Each line starts with its first DOITT_ID for validation.
The second command checks that the installed binary matches a new bake. After uv has
cached the dependencies, add `--offline` immediately after `uv run` for a fully disconnected run.

### Refresh the time-sensitive records

Only use `--refresh-eras` to update the table. It reads the current footprint geometries,
lot links and PLUTO data, reusing cached snapshots if present. To obtain a fresh snapshot,
move `manhattan.geojson`, `manhattan-lots.csv` and `pluto.csv` out of the cache together.
The two footprint exports must have identical IDs. Digests of all three inputs are written
into the table. A refresh may change both the table and the binary.

```sh
uv run --python 3.12 tools/manhattan_survey.py --refresh-eras --verify
uv run --python 3.12 tools/manhattan_survey.py --refresh-eras
```

The first command previews the table in the cache and fails if it differs from the
checked-in one. Review the differences before running the second command.

## What the renderer uses

* The bake reads Manhattan BINs from delivery areas 12, 13, 15 and 19. It converts State
  Plane New York Long Island coordinates and US survey feet to geographic rings and
  metres. It subtracts the lowest survey elevation per building and reconstructs
  successively smaller decks from the union of roof faces above each level. Small
  parapets are combined. Courtyards remain open. Sloping roofs are approximated by steps.
* A changed BIN, redevelopment, a poor footprint match or a major height change retires
  an old solid. The latest ordinary map may itself be incomplete. Construction age and
  land use guide materials and openings. PLUTO describes tax lots. In mixed apartment
  complexes where all commercial area is retail, the bake estimates which buildings
  contain shops by allocating the reported floor area to larger footprints first.
  The materials, exact shop positions and tenants are inferred.
* Every level shares one base-ground sample and one visibility rank. A worker masks
  duplicate map footprints and keeps only one geometry owner across tile boundaries.
  Rooftop service boxes use clear space away from higher wings. A separate zoom-13
  silhouette uses one or two oriented volumes per tower of at least 60 m. The parent
  and the detailed child share the same fade threshold and owner quadrant. Larger
  authored landmarks are excluded at both levels and drawn once via the landmark pass.
* The street inventory supplies locations, species and trunk diameters for trees
  recorded alive in 2015. Their present-day survival, heights and crown widths are
  estimates. Diameter and genus guide height and branch form, with a coarse height
  check against 2017 laser returns. The city’s tree survey is distinct from the
  higher-detail Central Park layer, whose coverage takes precedence.

## Format and tests

FMS2 is little-endian. Its 16-byte header contains the magic, page count, payload
size and FNV-1a checksum of the payload. Each page has a zoom byte, two 16-bit XYZ
tile coordinates and a 32-bit byte length. The runtime shares the compressed
coordinates between workers. No network service is required for this asset.

Zoom-14 pages begin with a 16-bit tree count and seven bytes per tree. Each following
building has a stable record number, use/era code, volume count and top height.
A zero count means that a neighbouring tile owns the mesh and only its ground mask
is recorded here. Stacked buildings include a candidate service position and clearance.
Each volume has floor and roof heights in decimetres, followed by rings of signed
16-bit coordinate pairs in units of 1/49152 of a tile relative to its centre.
Zoom-13 pages instead store a record number, use/era code, shared anchor, orientation
and one or two oriented boxes in decimetres.

The `manhattan_survey` CTest target exercises malformed and absent files, a sloped
foundation, picking, street-tree placement and near/distant matching. When the asset
is installed, it additionally verifies every survey page, the 500 Fifth Avenue
setbacks, slot capacities and stock vector loading where those map tiles are present.

## Sources and terms

The data products below are adapted from City of New York sources. The City provides
them without warranty. The City has not reviewed or endorsed this rendering.
See [NYC Open Data terms](https://opendata.cityofnewyork.us/overview/#termsofuse)
and [Open Data Technical Standards Manual, section 2.3.2](https://opendata.cityofnewyork.us/wp-content/uploads/NYC_OpenData_TechnicalStandardsManual.pdf#page=6).

* NYC Office of Technology and Innovation, formerly DoITT. [NYC 3D Building Model](https://data.cityofnewyork.us/d/tnru-abg2),
  2014 aerial capture published in 2016, [multipatch archive](https://maps.nyc.gov/download/3dmodel/DA_WISE_Multipatch.zip)
  and [metadata](https://github.com/CityOfNewYork/nyc-geo-metadata/blob/main/Metadata/Metadata_3DBuildingModel.md).
* NYC Office of Technology and Innovation. [Building Footprints](https://data.cityofnewyork.us/d/5zhs-2jue),
  snapshot retrieved 14 December 2026.
* NYC Department of City Planning. [Primary Land Use Tax Lot Output](https://data.cityofnewyork.us/d/64uk-42ks),
  version 26v3, retrieved 14 December 2026. See the [PLUTO data dictionary](https://s-media.nyc.gov/agencies/dcp/assets/files/pdf/data-tools/bytes/pluto_datadictionary.pdf).
* NYC Department of Parks and Recreation. [2015 Street Tree Census](https://data.cityofnewyork.us/d/uvpi-gqnh),
  Manhattan subset retrieved 14 December 2026.
* NYC and Quantum Spatial. [2017 New York City lidar, NOAA Digital Coast](https://www.fisheries.noaa.gov/inport/item/64728),
  used for validation and approximate crown-height calibration. No point cloud is
  distributed or required by the bake.
