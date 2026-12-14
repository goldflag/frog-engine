# Local place search

Press **F**. Type a name or paste decimal latitude and longitude with a comma or space between them. Include a country after a comma to disambiguate cities, as in `London, Canada`. Select a row with the arrow keys. Click it or press **Enter** for a daylight arrival at 14:30 local solar time. **Shift+Enter** keeps the sun fixed to Earth. **Esc** closes the panel. Typing pauses the camera.

Run `python3 tools/places.py` to build the optional city index. It downloads and verifies a pinned 637 KiB archive, reads the DBF records with the Python standard library, orders them by the source's estimated population and writes `data/places.tsv`. Check the result with `python3 tools/places.py --verify` or regenerate with `--offline` once the archive is cached. The 7,342 records take about 286 KiB. The 18 built-in destinations, including the 11 [San Francisco landmark entries](landmarks.md), and decimal coordinates also work without the file.

Try `181 Fremont`, `Golden Gate Park`, `Coit Tower`, `Alcatraz Island` or `Bay Bridge`. The search and camera picker use a shared catalogue of named models.

The index uses the ASCII name field and country. Some diacritics are folded when pasting. Coverage is selective, so a street address, a small town or a non-Latin spelling may have no match. The local search sends no text to a server. With streaming enabled the viewer requests map tiles for the selected destination.

The camera travels along a great-circle arc, gaining height for long trips and descending over the selected point. While aloft it requests the destination tiles. An offline search stops at a regional scale when local data is unavailable. Drag, scroll or use the movement keys to take over midflight. The command line form `--place "Lima, Peru"` starts directly above a match. Use `--at` for a specific camera altitude, heading and pitch.

## Source

Made with [Natural Earth](https://www.naturalearthdata.com/), [Populated Places Simple at 1:10m, version 5.1.2](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-populated-places/). See the [public domain terms](https://www.naturalearthdata.com/about/terms-of-use/). The index retains rounded coordinates, an ASCII label and a country name. It omits the original population attributes.
