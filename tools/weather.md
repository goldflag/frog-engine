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

The sky shader integrates molecular and aerosol scattering, solar extinction and ozone absorption through a spherical atmosphere. The GPU precomputes [atmospheric tables](../src/gpu_weather.cpp) for two air profiles. Heights in the air equations use kilometres. Weather, geometry and ray intervals use metres.

A [three-dimensional cloud field](../shaders/cloud_field.glsl) combines cellular noise with larger moisture patterns in Earth-fixed coordinates. Wind shear tilts the updrafts. The [main march](../shaders/cloud_transport.glsl) intersects the cloud shell out to 126 km, varies the step with range and stops early in dense cloud. It estimates light from the sun, sky and nearby scattering. A separate [low layer](../shaders/cloud_scud.glsl) breaks up the space under the deck. The [resolve](../shaders/cloud_resolve.comp) accumulates radiance and distances in a half-resolution buffer. Local sun columns and reflected radiance share the field with terrain and water. Clouds can show history artifacts on fast cuts and at thin, high-contrast silhouettes.

The [terrain pass](../shaders/uplift.comp) estimates how much moist air rises over the windward slopes. It reads nearby elevations along and across the wind on a 192 × 192 grid shared by the camera, reflections and sun columns. The effect is most visible on the [Kauaʻi flight](coastal_relief.md). The weather field approximates an upslope cloud bank and haze, with weaker lift in the lee. It does not simulate atmospheric flow around individual mountains.

The [irradiance pass](../shaders/irradiance.comp) integrates nearby sun columns across both a narrow cone and a broader section of sky. This distributes part of the intercepted daylight to nearby shaded surfaces. The [reference images](https://commons.wikimedia.org/wiki/File:Na_Pali_coast_Kauai_2.jpg) show shadows on the ridge with sunlight reaching parts of the lower slopes. Compare that to [cloud near Jungfrau](https://commons.wikimedia.org/wiki/File:Summit_of_Jungfrau_reveals_itself_from_the_clouds_in_2012_August.jpg).

Dense fog in a shallow low layer forms a rolling marine inversion. In the fog preset this bank replaces the upper deck. Its height varies with the wind-driven field. Bridge towers, ridges and rooftops can emerge while lower spans remain hidden. Low visibility in a deep rain or snow layer keeps the overhead cloud.

Thin ice clouds sit at 10.5 km. The local volume fades between eye heights of 12 and 28 km as the orbital view fades in a static global cloud map between 10.5 and 44 km. The orbital map lies on a spherical shell at 8.8 km. Fine detail fades as the area covered by each pixel grows. The two representations can show different cloud positions. The sky, phase functions and cloud self-shadowing approximate appearance and do not supply calibrated sensor radiance or flight dynamics.

## Photographic comparisons

Use these Wikimedia Commons photographs to compare shape, light and visibility. Local coverage, camera exposure and the sun angle can differ from the photographs.

| View | Check |
| --- | --- |
| [Cumulus from above](https://commons.wikimedia.org/wiki/File:Cumulus_clouds_as_seen_from_an_airplane.JPG) and [towering cumulus](https://commons.wikimedia.org/wiki/File:Cumulus_congestus_and_cumulonimbus_calvus.jpg) | Look for clusters at different heights, bright updrafts and shaded flanks. |
| [Overcast Manhattan](https://commons.wikimedia.org/wiki/File:Lower_Manhattan_Seen_from_Jersey_City.jpg) and [a London storm](https://commons.wikimedia.org/wiki/File:Storm_Clouds_over_London.jpg) | Look for light behind a textured deck and darker low fragments beneath it. |
| [Golden Gate from Battery Spencer](https://commons.wikimedia.org/wiki/File:Golden_Gate_Bridge_Above_the_Fog_from_Battery_Spencer.jpg) and [the bridge in fog](https://commons.wikimedia.org/wiki/File:Golden_Gate_Bridge_Emerging_from_Fog%2C_San_Francisco.jpg) | Check the change in visibility along the span and between the deck and towers. |
| [Sunset above cloud](https://commons.wikimedia.org/wiki/File:Sunset_view_from_an_airplane_window_above_the_clouds.jpg) and [Tokyo at dusk](https://commons.wikimedia.org/wiki/File:Tokyo_Tower_Sunset_Gradient_Panorama_from_Roppongi_Observation_Deck_-_Ed_Stuurman.jpg) | Follow the transition from the warm horizon to cooler sky overhead. |

## Reproduction and checks

`src/weather.cpp` writes the profile to `Frame::weather` (coverage control, base, thickness and near-surface extinction per kilometre) and `Frame::wind` (east, south, precipitation and seconds). Cloud travel in metres is `wind.xy * wind.w + advection.xy`. The correction lets a wind change preserve the accumulated displacement. The same fields are declared in `shaders/frame.glsl`.

Build the `weather_tests` target and run `ctest --test-dir .build/release -R '^weather$' --output-on-failure` with the appropriate build path. The checks cover profile ranges and names, repeatable time seeks and the noise field. The `observations` and `ephemeris` tests exercise station selection and dated lighting.
