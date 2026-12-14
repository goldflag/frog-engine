# Interiors behind glass

Nearby apartments, offices and [shopfronts](facades.md) can use an optional 24 MiB texture array. It contains 24 interior views and 24 original arrangements of furniture or merchandise. The inferred displays follow the invented businesses on the signs. These rooms illustrate a use of the building. They have no connection to its actual occupants.

## Build the optional pack

Install uv, curl and Blender 5 with `blender` on PATH. The conversion was tested with Blender 5.2 and the CPU Cycles renderer. Run from the project root.

```sh
uv run tools/rooms.py
uv run tools/rooms.py --verify
```

The [converter](rooms.py) fetches 20 two-kilopixel Radiance HDR panoramas from Poly Haven, checks them against [the source digests](rooms.sha256), then caches them in `.build/rooms`. [Blender](room_displays.py) constructs all the props from primitives and curves, including the silhouettes of the leaves, garments and shelves. Renders are cached in `.build/rooms/displays`. Rebuild them with `uv run tools/rooms.py --render` after changing the models. With the inputs and Python environment cached, `uv run --offline tools/rooms.py` can repack the layers locally.

The result is `data/rooms.bc7.bin`. The verification command checks the expected 25,165,440 bytes and prints the SHA-256 digest. Different Blender or denoiser versions can change the output. [Runtime staging](runtime_files.py) includes this file when present. A missing pack or a device without BC7 support selects the existing procedural interior path. The renderer never downloads the pack.

## Projection and storage

[Room projection](../shaders/room_atlas.glsl) intersects a view ray with a shared box behind the opening. The hit point selects a direction from the centre of the open face. Curtains, fittings, the nearer display and the room box have separate depths. [Display placement](../shaders/shop_rooms.glsl) reserves the actual entrance bay, so a shelf in a neighbouring window can remain visible through the door at a grazing angle. Reflections and rain distortion stay on the outer glazing.

Each BC7 UNORM level stores all 36 array layers together, from 1024 × 512 down to 8 × 4. The first 24 are cropped 180-degree hemispheres. The converter exposes the source midtones, compresses the highlights and stores the fourth root of one quarter of linear radiance. Each of the remaining 12 layers holds two square display images. Their colour channels contain coverage times the square root of linear colour. Filtering uses premultiplied linear light before encoding. The shader bounds both mip samples to the selected half to prevent adjacent displays from leaking into one another.

Window groups share one viewpoint and one lighting variation. The model approximates the view from outside. Individual props are rendered on a plane, so their sides have limited depth at very shallow angles. The original photos can also contain light from another window. The renderer uses the city's occupancy and daylight controls for its own lighting.

## Photo sources

The following high dynamic range images are [CC0 assets from Poly Haven](https://polyhaven.com/license). Some contribute two different directions to the pack. Only the processed hemispheres are packaged.

| Panorama | Artists |
| --- | --- |
| [Blue Photo Studio](https://polyhaven.com/a/blue_photo_studio) | Sergej Majboroda |
| [Brown Photostudio 03](https://polyhaven.com/a/brown_photostudio_03) | Sergej Majboroda |
| [Brown Photostudio 05](https://polyhaven.com/a/brown_photostudio_05) | Sergej Majboroda |
| [Cabin](https://polyhaven.com/a/cabin) | Greg Zaal |
| [Colorful Studio](https://polyhaven.com/a/colorful_studio) | Sergej Majboroda |
| [Comfy Café](https://polyhaven.com/a/comfy_cafe) | Sergej Majboroda |
| [Decor Shop](https://polyhaven.com/a/decor_shop) | Sergej Majboroda |
| [Gear Store](https://polyhaven.com/a/gear_store) | Dimitrios Savva, Jarod Guest |
| [Kiara Interior](https://polyhaven.com/a/kiara_interior) | Greg Zaal |
| [Large Corridor](https://polyhaven.com/a/large_corridor) | Sergej Majboroda |
| [Lythwood Lounge](https://polyhaven.com/a/lythwood_lounge) | Greg Zaal |
| [Photo Studio London Hall](https://polyhaven.com/a/photo_studio_london_hall) | Sergej Majboroda |
| [Relax Inn Seaview Suite](https://polyhaven.com/a/relax_inn_seaview_suite) | Dario Barresi, Jenelle van Heerden |
| [St. Fagans Interior](https://polyhaven.com/a/st_fagans_interior) | Morgan Evans |
| [Warm Bar](https://polyhaven.com/a/warm_bar) | Greg Zaal, Jarod Guest |
| [Warm Reception Dinner](https://polyhaven.com/a/warm_reception_dinner) | Dimitrios Savva, Jarod Guest |
| [Warm Restaurant](https://polyhaven.com/a/warm_restaurant) | Greg Zaal, Jarod Guest |
| [Warm Restaurant Night](https://polyhaven.com/a/warm_restaurant_night) | Greg Zaal, Jarod Guest |
| [Witsand Woolshop](https://polyhaven.com/a/witsand_woolshop) | Jenelle van Heerden |
| [Wooden Lounge](https://polyhaven.com/a/wooden_lounge) | Greg Zaal |
