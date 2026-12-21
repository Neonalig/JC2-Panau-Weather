# Panau Weather

![Panau Weather](artwork/cover.png)

[Installation and testing](INSTALL.md)

Varied weather that follows the biome, as in JC3 and JC4. Snow falls in the northern mountains, sandstorms blow and the air shimmers in the desert, thunderstorms roll over the jungle and fog settles in the morning. Fog, haze and sky colour follow the surroundings, and nights last long enough to play in.

The mod drives the game's own cloud cover, precipitation, sky gradients and fog. No game file is replaced. With Graphics Options 0.12.3 or later, its Height Fog, Volumetric Clouds, sky haze, Enhanced Precipitation and sea state follow the weather and biome too, with a slowly turning wind.

## Settings

| Setting | Effect |
| --- | --- |
| Weather Cycle | Varied (default) or Vanilla. Varied picks clear, cloudy, overcast, rain, thunderstorm, fog, snowfall, blizzard or sandstorm by the biome's odds. |
| Bad Weather | Rare, Normal (default) or Often. Scales the odds of everything but clear and cloudy. |
| Weather Length | 5, 10 (default) or 20 minutes on average. |
| Weather Transition | Instant, 10, 30, 60 (default) or 120 seconds per change in the weather cycle. Clouds build before rain starts and rain stops before they clear. Set Weather, Set Time and the Test Tour switch at once. |
| Biome Lighting | Enabled (default) or Vanilla. In overcast and bad weather, snow: thick white haze, desert: warm haze, jungle: humid haze. Panau City keeps a faint smog colour. Clear and Cloudy keep the stock distance everywhere. |
| Heat Shimmer | Off, Subtle (default) or Strong. Distant desert air ripples from 09:00 to 18:00 under a clear sky. |
| Day Length | Real minutes from 06:00 to 18:00. Vanilla (about 42), 20, 30 (default), 45 or 60. |
| Night Length | Real minutes from 18:00 to 06:00. Vanilla (about 8), 10, 15 (default), 20 or 30. |

Rain falls as snow in the snow biome, thunderstorms there are blizzards, and storms in the desert are sandstorms. Thunderstorms bring the game's lightning. Snowflakes are drawn white instead of the game's blue-violet, and sandstorms blow tan sand particles sideways past the camera with no rain sound or lightning. A mission or cutscene that sets the weather keeps it for 10 minutes. Any other change to the cloud cover, such as loading a save, keeps it for 20 s before the cycle fades back in.

| Biome | Clear | Cloudy | Overcast | Rain | Storm | Fog | Snowfall | Blizzard | Sandstorm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Temperate | 32 | 24 | 14 | 14 | 6 | 10 | | | |
| Jungle | 24 | 22 | 12 | 22 | 12 | 8 | | | |
| Desert | 44 | 22 | 8 | 3 | | 4 | | | 19 |
| Snow | 20 | 18 | 12 | | | 8 | 30 | 12 | |
| City | 32 | 26 | 16 | 14 | 6 | 6 | | | |

Odds are relative, at Normal. Fog is three times as likely from 04:00 to 09:00.

## Cheats

Panau Weather adds a page to the Asset Composition cheat menu (F6, or RB + D-pad Left on a controller). Changes apply at once. Set Time sets the clock to the chosen hour. Set Weather switches at once and holds the weather until Cycle. Freeze Time, Time Speed (1x, 10x, 60x) and Force Biome stay on until turned off. Set Weather holds the chosen weather in every biome.

The Test Tour subpage has Start Quick Tour and Start Full Tour. While a tour runs, the cheat menu opens on Test Tour and shows only the current step, such as "Step 12/36: Rain, Jungle, 13:00", and Stop Tour. A tour holds each weather in a forced biome at set hours with the clock frozen, saves a screenshot of each without the HUD, plus the presented frame (and an HDR10 PNG with HDR on), to `AssetComposition\Captures\Tour-<date>-<time>` with an `index.csv`, and shows a toast per step. Quick shoots each weather in its own biome at 13:00, 08:00, 19:00 and 00:00 (36 shots, about 3 minutes). Full adds each weather in every other biome at 13:00 (72 shots, about 5 minutes). Each shot waits at least 3 s. With Asset Composition 0.27.2 or later the cheat menu shows the tour as a small translucent panel. `tour.json` records the game, Asset Composition, Graphics Options, Panau Weather and every other mod version, and the Panau Weather, Graphics Options and Asset Composition settings. Stop Tour ends it. When a tour ends or stops, the hour, the weather cycle and the surroundings return to where they were. Start Quick Tour and Start Full Tour do nothing while a tour runs.

## Build

From the JC2 workspace, run `& './Vortex Extension/build-fomods.ps1' -Project 'Panau Weather'`. Packages go in `releases/`.
