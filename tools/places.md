# Local place search

Use the search field, **F** or **/**. Type a name or paste decimal latitude and longitude with a comma or space between them. Include a country after a comma to disambiguate cities, as in `London, Canada`. Select a row with the arrow keys. Click it or press **Enter** to arrive at 14:30 local solar time. After you adjust the clock yourself, a search carries that local time to the new location. **Shift+Enter** keeps the sun fixed to Earth. **Esc** closes the panel. Typing pauses the camera. Use the mouse or arrow keys to position the cursor, Shift to extend a selection, and the usual select all, copy and paste shortcuts.

Click a label to travel there. Labels favour large cities from orbit and admit smaller places and landmarks as you zoom in. They use population order, screen space and sampled terrain heights. A building or a narrow ridge can still hide the actual site. Hide all labels with the layers button.

Right-click a visible point on the surface to inspect its coordinates and approximate terrain height. **Copy coordinates** places decimal latitude and longitude on the clipboard. **Fly closer** follows a curved approach. **Ground view** takes you directly to standing height, where the camera follows terrain as new tiles load. Use **Map** to explore again from there.

Run `python3 tools/places.py` to build the optional city index. It downloads and verifies a pinned 637 KiB archive, reads the DBF records with the Python standard library, orders them by the source's estimated population and writes `data/places.tsv`. Check the result with `python3 tools/places.py --verify` or regenerate with `--offline` once the archive is cached. The 7,342 records take about 286 KiB. Built-in destinations, including [San Francisco landmarks](landmarks.md), and decimal coordinates also work without the file.

Try `181 Fremont`, `Golden Gate Park`, `Coit Tower`, `Alcatraz Island` or `Bay Bridge`. The search and camera picker use a shared catalogue of named models.

The index uses the ASCII name field and country. Some diacritics are folded when pasting. Coverage is selective, so a street address, a small town or a non-Latin spelling may have no match. The local search sends no text to a server. With streaming enabled the viewer requests map tiles for the selected destination.

The camera travels along a great-circle arc, gaining height for long trips and descending over the selected point. While aloft it requests the destination tiles. An offline search stops at a regional scale when local data is unavailable. Drag, scroll or use the movement keys to take over midflight. The command line form `--place "Lima, Peru"` starts directly above a match. Use `--at` for a specific camera altitude, heading and pitch.

## Source

Made with [Natural Earth](https://www.naturalearthdata.com/), [Populated Places Simple at 1:10m, version 5.1.2](https://www.naturalearthdata.com/downloads/10m-cultural-vectors/10m-populated-places/). See the [public domain terms](https://www.naturalearthdata.com/about/terms-of-use/). The index retains rounded coordinates, an ASCII label and a country name. It omits the original population attributes.
