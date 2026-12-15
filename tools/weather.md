# Atmosphere and weather

Open **Time & weather** at the top right. The clock shows apparent solar time at the camera. The gold part of the slider marks daylight at that latitude. **Sunrise** and **Sunset** use the geometric horizon and ignore mountains and refraction. At latitudes without a crossing, the buttons offer morning and evening instead. The arrows step by 15 minutes. Play advances through 24 hours in about 69 seconds.

Drag **Sun path** to choose a date within the starting year. The original June solstice sky uses June 2021 for the Moon and stars. **Reset** restores that sky. Supply `--date` or `--utc` to choose a different starting year.

Use the **Weather** tab for profiles, nearby **Airport** reports, cover, haze and lightning. To return to the profile's cloud cover and haze, press **Reset cloud cover and haze** or select a preset. Regional weather is most apparent close to the ground. The cloud-cover slider also adjusts the cloud image and shadow seen from orbit. **Wind & sea** shows the direction the wind comes from, measured clockwise from true north. **Use wind from weather** releases a manual override. Changes to the wind preserve the drift of clouds already on screen.

Press **V** in flight to cycle conditions, or use `--weather` to choose a profile. For a repeatable comparison, keep the camera, local solar hour, scene time and tile cache fixed. `--time` sets the scene clock in seconds and advances a route camera. `--at` fixes the starting camera independently of that clock.

```sh
./run.sh --offline --view 0 --time 114 --weather storm
./run.sh --offline --view 0 --time 165 --weather fog
./run.sh --offline --at 37.795 -122.385 960 279 12 --hour 18.3 --weather broken
./run.sh --offline --at 46.57 7.99 5400 303 -4 --hour 19.85 --weather broken --clean --still captures/alps.png
```

Use `--no-clouds` to isolate the clear atmosphere. It suppresses the cloud layers, their shadows, precipitation and extra mist. The selected wind can still drive the sea. Selecting `--weather clear` also sets a light breeze.

## Profiles

The deck heights are nominal metres above mean sea level. The cloud base can descend locally on warm, humid slopes. Local cloud tops vary under the upper bound. Wind components are metres per second toward the east and south. A profile sets the weather over the region in view. The field is procedural and has no dependency on a forecast service.

| Profile | Base | Top | East | South | Appearance |
| --- | ---: | ---: | ---: | ---: | --- |
| `clear` | — | — | 3 | 0.5 | Molecular air and aerosol haze |
| `fair` | 1,650 | 3,170 | 8 | 2 | Scattered cumulus and thin cirrus |
| `broken` | 1,680 | 4,080 | 12 | 4 | Taller cumulus, moving shadows and sun shafts |
| `overcast` | 1,140 | 3,120 | 14 | 5 | Broad dry deck with fragments below |
| `rain` | 850 | 3,450 | 12 | 8 | Streaks, low broken cloud and reduced visibility |
| `storm` | 1,150 | 9,970 | 23 | 9 | High towers, a second low layer, heavy rain and lightning |
| `fog` | 1,150 | 1,930 | 2 | 1 | Rolling marine inversion in place of the upper deck |
| `snow` | 1,130 | 3,910 | 3 | −1.7 | Low fragments, snowflakes and haze |
| `cumulus` | 1,270 | 9,500 | 7 | −4 | Deep convection |
| `front` | 1,780 | 5,420 | 17 | 5 | Wind-driven deep layer over a broken lower shelf |
| `showers` | 1,250 | 6,410 | 11 | 8 | Low cloud and lighter rain under the main layer |

`--no-lightning` suppresses storm flashes. `--no-waves` disables the dynamic ocean spectrum. The `--view 14` route has a scripted change from broken skies into rain. An explicit weather selection overrides the route.

### Wind override

`--wind FROM_DEG MPS` fixes the wind for the whole session. Give the direction **from** true north clockwise in degrees (0–360) and the speed in metres per second (0–120). For example, `--wind 90 5` gives a westward wind. A speed of zero is calm. This overrides the wind in a preset or an observation and leaves the cloud and precipitation settings intact. The pose CSV records the resulting east and south velocity components.

A [camera list](../README.md) can instead append `wind_from_deg,wind_mps` after its last column to vary the wind between rows. Each row represents a separate exposure. The clock restarts from the value in that row.

## Observations

Press **M** or start with `--weather live` to enable [NOAA Aviation Weather Center METAR data](https://aviationweather.gov/data/api/). An HTTPS request retrieves their [global cache](https://aviationweather.gov/data/cache/metars.cache.csv.gz). The viewer selects an airport locally within 165 km, with a preference for the previous station near a boundary. The HUD gives the station and report time in UTC. Reported cloud, precipitation, visibility, temperature and wind inform a procedural local scene. The graphics approximate conditions near one station. Never use them for flight planning or navigation.

```sh
./run.sh --view 10 --weather live
./run.sh --offline --view 10 --weather live
./run.sh --offline --view 10 --weather-file snapshot.csv.gz --still captures/replay.png
```

A window can refresh the file every ten minutes. Current reports must be at most three hours old and no more than 15 minutes ahead of the system clock. `--offline` and `--no-stream` forbid downloads. With `--weather live` they only use `weather-v1/metars.csv.gz` under the chosen cache. An explicit `--weather live` allows weather requests even for offscreen work unless one of these switches is set.

A capture waits for one snapshot and retains it throughout. An empty or stale feed fails a capture. With valid reports elsewhere and none nearby the local profile is fair. For repeatable conditions use `--weather-file` and a saved NOAA-format CSV with header, optionally gzip compressed. The file may contain historical reports. Its timestamps do not set the sun or the scene clock.

## Date and sun

Set `--date YYYY-MM-DD` for the seasonal foliage and solar declination at 12 UT on that date. `--hour` specifies local apparent solar time. `--utc YYYY-MM-DDTHH:MM:SSZ` instead computes the apparent solar direction at an instant, including the equation of time. It supplies the starting hour and excludes `--hour` and `--cameras`. The [ephemeris](../src/ephemeris.cpp) follows the [US Naval Observatory approximation](https://aa.usno.navy.mil/faq/sun_approx). Subsequent time-of-day changes rotate this sky at fixed declination. Scene seconds animate wind, rain and traffic separately. Undated shots retain the original summer appearance. The [night sky](night_sky.md) uses the same date, observer and rotation for stars, the lunar disc and directional moonlight.

## Rendering

The sky shader integrates molecular and aerosol scattering, solar extinction and ozone absorption through a spherical atmosphere. The GPU precomputes [atmospheric tables](../src/gpu_weather.cpp) for two air profiles. Heights in these equations use kilometres. Cloud geometry and ray intervals use metres. The model draws on [Hillaire's real-time atmosphere work](https://diglib.eg.org/server/api/core/bitstreams/f17c98cb-60c8-4a58-b459-181dd009ef4e/content). At twilight, the sky follows the apparent horizon from the current altitude. The [camera meter](../shaders/meter.frag) measures the solar disk and surrounding glow separately so that hiding the disk behind a cloud or the horizon changes the exposure smoothly.

### Cloud shape and lighting

The [cloud field](../shaders/cloud_field.glsl) combines cellular noise with larger moisture patterns in Earth-fixed coordinates. Wind shear tilts the updrafts. In shallow convection, [horizontal rolls](../shaders/cloud_rolls.glsl) favour rows of cumulus aligned with the wind. Their spacing and strength vary across moist and dry regions. Deep convection allows groups of towers to grow through the lower bank. A strong updraft spreads into a smoother ice cap near the top of the layer. [Low fragments](../shaders/cloud_scud.glsl) have their own base and optical thickness.

The [terrain pass](../shaders/uplift.comp) estimates how much moist air rises over the windward slopes. It reads nearby elevations along and across the wind on a 192 × 192 grid shared by the camera, reflections and sun columns. Try the [Kauaʻi flight](coastal_relief.md) to see the windward cloud bank and haze. The estimate omits the detailed flow around individual mountains.

The [main march](../shaders/cloud_transport.glsl) varies the step with distance, filters turbulence by the projected pixel footprint and stops early in thick cloud. [Cloud lighting](../shaders/cloud_light.glsl) uses a droplet phase function fitted for a 12 µm diameter, following [Jendersie and d’Eon, equations 3–7](https://research.nvidia.com/labs/rtr/approximate-mie/). A finite cap limits the unresolved forward peak. Broader scattering lobes approximate successive bounces. Light probes along the solar ray can reach a neighbouring tower. A storm discharge lights the condensate around the upper stroke, with its contribution attenuated by the cloud between it and the camera.

Three overlapping [sun transmission maps](../shaders/cloud_beams.comp) span roughly 25, 61 and 172 km. The [irradiance pass](../shaders/irradiance.comp) uses the blocked light to estimate how much daylight returns to shaded surfaces. Compare [sunlit slopes on Kauaʻi](https://commons.wikimedia.org/wiki/File:Na_Pali_coast_Kauai_2.jpg) with [cloud near Jungfrau](https://commons.wikimedia.org/wiki/File:Summit_of_Jungfrau_reveals_itself_from_the_clouds_in_2012_August.jpg).

Between 3.2 and 9.5 km the engine blends in a fourth map. It traces sunlight at the ground points visible through the camera, so individual cells of a distant shadow map no longer dominate bright reflections at sea. Steep slopes and objects above the estimated ground height fall back to the regional maps. Frame 31 of the camera list shows the effect in the sunlit water off California at 26 km.

In flight, [quadratic B-spline filtering](../shaders/weather.glsl) smooths the transition across neighbouring samples. Frozen exposures of four samples or more move the projected map through several positions and integrate the resulting light. This keeps the finer shadow detail in still images.

### Air between the eye and the ground

The [aerial volume](../shaders/aerial.comp) records 16 samples of accumulated optical depth and illumination per ray on a quarter-resolution grid. It reuses two temporary cloud buffer layers after reconstruction. Each visible surface samples this integral at its own distance. On humid afternoons this produces shafts of light between shadows. In wet weather, the rain bands begin under the denser parts of the deck and shift downwind.

A shallow marine inversion lets bridge towers, ridges and rooftops emerge while lower spans remain hidden. The same layer casts shadows and softens the sky reflected in water and glass. In the fog preset the rolling bank replaces the upper deck. Low visibility in a deeper rain or snow layer keeps the overhead cloud. Lamps and lightning also use the resolved cloud depths.

After dark, fog and low clouds pick up light from the area beneath the visible bank. The [night radiance lookup](../shaders/night_radiance.glsl) uses local VIIRS measurements when available and the global night map elsewhere. This lets a bank crossing a harbour glow near the shore and stay darker over water.

### Atmospheric optics

Look toward the sun through thin ice cloud for a [22° halo](https://cloudatlas.wmo.int/22-halo.html). The shader varies the strength with the ice field and optical depth, with a faint red fringe on the inside. A thick bank in front of the ice can hide part of the ring.

With sunlight behind the camera and a shower ahead, a [primary rainbow](https://cloudatlas.wmo.int/en/primary-rainbow.html) can appear about 42° from the antisolar direction. A [weaker secondary bow](https://www.weather.gov/fgz/Rainbow) has reversed colours. Both are approximate RGB scattering profiles. The illuminated rain along the ray determines how much of the arc is visible.

### Flight and orbit

[Cirrus](../shaders/cirrus.glsl) occupies the layer between 9.8 and 11.2 km. Fine trails use display resolution from below. A flight through the layer samples the volume along the viewing ray. The range of the main cloud field grows from 126 km near the ground to 236 km in the stratosphere. Local weather gives way to [orbital clouds](../shaders/orbital.glsl) with distance and between eye heights of 48 and 96 km. The static global map supplies cover. The shader estimates the split between banks at 2.82 and 8.86 km. The two fields can differ during the transition. The heights, light levels and weather fields are visual estimates.

The [cloud resolve](../shaders/cloud_resolve.comp) keeps radiance and scattering distances at half resolution. During steady flight it updates one of four interleaved positions per frame and reprojects the remaining samples with camera motion and wind. The [final resolve](../shaders/resolve.frag) uses the cloud distance where the bank hides the ground. Both passes use a [five-tap cubic filter](../shaders/history_filter.glsl) to retain cloud detail through a turn. They constrain the result to the colours of nearby pixels in the current view.

A camera cut, rapid crossing of a nearby bank or frozen exposure evaluates the entire cloud buffer. This costs more GPU time. Thin edges can still soften or shimmer during rapid motion.

## Photographic comparisons

Use these Wikimedia Commons photographs to compare shape, light and visibility. Local coverage, camera exposure and the sun angle can differ from the photographs.

| View | Check |
| --- | --- |
| [Cumulus from above](https://commons.wikimedia.org/wiki/File:Cumulus_clouds_as_seen_from_an_airplane.JPG) and [towering cumulus](https://commons.wikimedia.org/wiki/File:Cumulus_congestus_and_cumulonimbus_calvus.jpg) | Look for clusters at different heights, bright updrafts and shaded flanks. |
| [Overcast Manhattan](https://commons.wikimedia.org/wiki/File:Lower_Manhattan_Seen_from_Jersey_City.jpg) and [a London storm](https://commons.wikimedia.org/wiki/File:Storm_Clouds_over_London.jpg) | Look for light behind a textured deck and darker low fragments beneath it. |
| [Golden Gate from Battery Spencer](https://commons.wikimedia.org/wiki/File:Golden_Gate_Bridge_Above_the_Fog_from_Battery_Spencer.jpg) and [the bridge in fog](https://commons.wikimedia.org/wiki/File:Golden_Gate_Bridge_Emerging_from_Fog%2C_San_Francisco.jpg) | Check the change in visibility along the span and between the deck and towers. |
| [Sunset above cloud](https://commons.wikimedia.org/wiki/File:Sunset_view_from_an_airplane_window_above_the_clouds.jpg) and [Tokyo at dusk](https://commons.wikimedia.org/wiki/File:Tokyo_Tower_Sunset_Gradient_Panorama_from_Roppongi_Observation_Deck_-_Ed_Stuurman.jpg) | Follow the transition from the warm horizon to cooler sky overhead. |

## Reproduction and checks

The [weather camera list](examples/weather.csv) contains 54 fixed views across all 11 presets. Frame numbers in the output files start at zero.

| Frames | What to look for |
| --- | --- |
| 0–2 | Sunset over the Bay, the last light above the Alps, and the Golden Gate in fog |
| 24–27 | A lightning event from different viewpoints |
| 31, 52–53 | Cloud and shadow detail from the stratosphere |
| 43–44 | A halo in thin ice cloud and a rainbow in a shower |
| 45–47 | Moonlight above the Alps, an overcast London evening and clear twilight over the Bay |
| 48–51 | Street lights scattering through marine fog and low cloud |

To render the set locally with the current terrain cache, run

```sh
./run.sh --offline --clean --size 2560x1440 --samples 16 \
  --cameras tools/examples/weather.csv --sequence captures/weather --poses captures/weather/poses.csv
```

`src/weather.cpp` writes the profile to `Frame::weather` (coverage control, base, thickness and near-surface extinction per kilometre) and `Frame::wind` (east, south, precipitation and seconds). Cloud travel in metres is `wind.xy * wind.w + advection.xy`. The correction lets a wind change preserve the accumulated displacement. The same fields are declared in `shaders/frame.glsl`.

Build the `weather_tests` target and run `ctest --test-dir .build/release -R '^weather$' --output-on-failure` with the appropriate build path. The checks cover profile ranges and names, repeatable time seeks, cloud history, lightning and the noise field. The `observations` and `ephemeris` tests exercise station selection and dated lighting.

For pixel checks, run `python3 tests/weather_render.py --validation` in a Python environment with Pillow and the Vulkan validation layer installed. It uses the local data and an empty tile cache. The checks include the sunset exposure ramp, repeated fog captures, climbs through 28 and 96 km, lightning with and without the flash, and moving-video output at an odd resolution. The ocean checks look for edges aligned with the 896 m spacing of the outer shadow map and for lines along either axis of the projected map in a live 1440p frame. Omit `--validation` to run the same comparisons without the layer.
