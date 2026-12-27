# Weather odds and tour captures

Rain falls as snow in the snow biome, thunderstorms there are blizzards, and storms in the desert are sandstorms. Thunderstorms bring the game's lightning. Snowflakes are drawn white instead of the game's blue-violet, and sandstorms blow tan sand particles sideways past the camera with no rain sound or lightning. A mission or cutscene that sets the weather keeps it for 10 minutes. Any other change to the cloud cover, such as loading a save, keeps it for 20 s before the cycle fades back in.

| Biome | Clear | Cloudy | Overcast | Rain | Storm | Fog | Snowfall | Blizzard | Sandstorm |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Temperate | 32 | 24 | 14 | 14 | 6 | 10 | | | |
| Jungle | 24 | 22 | 12 | 22 | 12 | 8 | | | |
| Desert | 44 | 22 | 8 | 3 | | 4 | | | 19 |
| Snow | 20 | 18 | 12 | | | 8 | 30 | 12 | |
| City | 32 | 26 | 16 | 14 | 6 | 6 | | | |

Odds are relative, at Normal. Fog is three times as likely from 04:00 to 09:00.

## Test Tour

The Test Tour subpage has Start Quick Tour and Start Full Tour. While a tour runs, the cheat menu opens on Test Tour and shows only the current step, such as "Step 12/36: Rain, Jungle, 13:00", and Stop Tour. A tour holds each weather in a forced biome at set hours with the clock frozen, saves a screenshot of each without the HUD, plus the presented frame (and an HDR10 PNG with HDR on), to `AssetComposition\Captures\Tour-<date>-<time>` with an `index.csv`, and shows a toast per step. Quick shoots each weather in its own biome at 13:00, 08:00, 19:00 and 00:00 (36 shots, about 3 minutes). Full adds each weather in every other biome at 13:00 (72 shots, about 5 minutes). Each shot waits at least 3 s. The cheat menu shows the tour as a small translucent panel. `tour.json` records the game, [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition), [Graphics Options](https://github.com/Neonalig/JC2-Graphics-Options), Panau Weather and every other mod version, and the Panau Weather, Graphics Options and Asset Composition settings. Stop Tour ends it. When a tour ends or stops, the hour, the weather cycle and the surroundings return to where they were. Start Quick Tour and Start Full Tour do nothing while a tour runs.
