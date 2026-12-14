# Ground and masonry materials

The local material pack uses sixteen [Poly Haven scans](https://polyhaven.com/textures), available under [CC0](https://polyhaven.com/license). The artists supply diffuse colour, OpenGL tangent normals and roughness. Distances in the shader use the physical scan size, with some variation to fit architectural courses and paving.

| Material | Artist |
| --- | --- |
| [Worn Asphalt](https://polyhaven.com/a/worn_asphalt) | Amal Kumar |
| [Concrete Pavement 02](https://polyhaven.com/a/concrete_pavement_02) | Charlotte Baglioni |
| [Brick Wall 02](https://polyhaven.com/a/brick_wall_02) | Dimitrios Savva |
| [Sandstone Blocks 04](https://polyhaven.com/a/sandstone_blocks_04) | Rob Tuytel |
| [Aerial Rocks 04](https://polyhaven.com/a/aerial_rocks_04) | Rob Tuytel |
| [Mossy Rock](https://polyhaven.com/a/mossy_rock) | Rob Tuytel |
| [Forest Ground 01](https://polyhaven.com/a/forrest_ground_01) | Rob Tuytel |
| [Sparse Grass](https://polyhaven.com/a/sparse_grass) | Amal Kumar |
| [Sand 02](https://polyhaven.com/a/sand_02) | Charlotte Baglioni |
| [Gravelly Sand](https://polyhaven.com/a/gravelly_sand) | Dario Barresi |
| [Painted Plaster Wall](https://polyhaven.com/a/painted_plaster_wall) | Amal Kumar |
| [Concrete Wall 001](https://polyhaven.com/a/concrete_wall_001) | Dimitrios Savva and Rico Cilliers |
| [Cobblestone Pavement](https://polyhaven.com/a/cobblestone_pavement) | Charlotte Baglioni |
| [Floor Pavement](https://polyhaven.com/a/floor_pavement) | Charlotte Baglioni and Dario Barresi |
| [Clay Roof Tiles 02](https://polyhaven.com/a/clay_roof_tiles_02) | Amal Kumar |
| [Roof Slates 02](https://polyhaven.com/a/roof_slates_02) | Rob Tuytel |

Run `uv run tools/materials.py` to prepare the pack. The script retrieves the individual 1K asset files into `.build/materials/`, verifies each against `tools/materials.sha256`, and builds `data/surface.bc7.bin`. Use `uv run tools/materials.py --verify` to check an existing pack offline.

The 32 slices occupy 42.7 MiB including mips. Even slices contain colour and roughness, odd slices hold normals. The engine skips the scans when the pack is absent or block compression is unavailable. No network requests for materials are made at runtime.
