# Panau Weather

Install Asset Composition 0.21.0 or later and deploy the ZIP through Vortex. Open **Mods** in the main or pause menu and choose Panau Weather. Settings apply when you resume play. Settings are saved per profile.

Keep Asset Composition's Tamper Checks disabled (the default). Panau Weather patches the clock tick call at 0x781E69, the environment update call at 0xA75314, the day cycle event handler and the four rain and snow speed operands at 0xA7C488, 0xA7C49E, 0xA7C4A6 and 0xA7C4C3, and the three precipitation colour operands at 0xA5402E, 0xA54039 and 0xA54049. A call site another mod hooked first is chained, and the log names it.

## Test

Enable Diagnostic Logging. `JC2PanauWeather.log` in the game folder records:

- the version, the settings, "Hooked the clock tick and the environment update.", "Pointed the rain and snow particle speeds and colour at the weather.", "Hooked the day cycle event." and "Registered the heat shimmer pass."
- on the first frame, "Found Graphics Options..." or "Graphics Options 0.10.3 or later is not loaded..."
- "Took the stock sky colours and fog." with the stock day, rain and snow fog values, and "Stock colour table N at noon..." for each colour table, after the world loads
- "Weather starts as ..." and "Weather X to Y over N s in Biome." at each change
- holds: "A mission or cutscene set the weather...", "Cloud cover set to ... by the game..." and "Weather cycle resumes..."
- every 10 s: clock time and rate, camera position, dominant biome and the share of each, weather and transition progress, seconds to the next change, the cover, rain, snow, gloom, fog, light, ground fog, drop box, wind and fall values written, the day fog block written, and the Graphics Options atmosphere sent
- "Cheat menu page added." on load, and "Cheat: ..." for each cheat applied
- "Heat shimmer reads the WxH linear depth copy." and "Drew the first heat shimmer frame..." the first time the shimmer draws, or one line naming why it waits
- "Precipitation: N particles (S snow) of T, ... spread in 0.5 s, open sky." twice a second for 5 s after Set Weather or a tour step
- "Test Tour ... started", "Tour N/M: ...", "Tour shot N saved: ...", "Test Tour Complete after ..." and "Test Tour restored ..." during a tour

Check in game:

1. **Clock.** Note the clock time in the log at two reports a few minutes apart. With the defaults, a game hour takes about 2.3 minutes in the day (3.5 minutes at 06:00-07:00 and 17:00-18:00) and 1.25 minutes at night. A full day and night takes about 45 minutes.
2. **Night.** Wait for 18:00. Night lasts about 15 real minutes. Set Night Length to Vanilla: the next night lasts about 8.
3. **Weather changes.** Set Weather Length to 5 minutes and Bad Weather to Often. Within 10 minutes the log shows at least one change, and the sky, fog and rain follow it over 1-2 minutes.
4. **Overcast.** Set Weather to Cloudy, then Overcast. Cloudy keeps a blue sky. Overcast turns the sky and distance grey and the light flat.
5. **Rain and thunder.** In the jungle or grassland, wait for Rain or Thunderstorm. Rain falls everywhere, dense and slanted. Thunderstorm rain is heavier, faster and more slanted than Rain, with lightning. The terrain stays its own colour, with no strong blue cast.
6. **Snow.** Fly to the snowy mountains in the north. The log's dominant biome reads Snow. Away from trees and roofs, during Rain, Thunderstorm, Snowfall or Blizzard, a steady, even fall of white (not blue) snowflakes, with no waves of flakes followed by empty air, drift down with no rain sound. Blizzard snow is dense, fast and blown sideways, in a white fog. In any weather the distance is whiter and the fog thicker than in the south.
7. **Desert.** Fly to the desert. The log reads Desert. The haze is warm. Between 10:00 and 17:00 under a clear sky, distant terrain and the horizon ripple. Heat Shimmer Strong makes it obvious, Off removes it. A Sandstorm turns the sky and air a pale dusty beige, with terrain fading out from about 150 to 300 m, down to the ground, in any biome with Set Weather. Tan sand, not white or grey, streams sideways past the camera with no rain sound or lightning, and stops under a roof. The log shows "Sand particles on" once.
8. **Fog.** Load a save at dawn or wait for Fog. Ground fog hides terrain and buildings past a few hundred metres, thickest near the ground, and the sky turns pale grey down to the horizon. The fog is grey-white at 08:00, 13:00 and 19:00, never blue, green or pink. Fly up a few hundred metres: the fog thins below.
9. **Biome blend.** Fly from the jungle into the snow. The lighting fades over about 10 s, with no sudden jump at the border.
10. **Missions.** Start a mission or cutscene with set weather. The log shows the hold, and the cycle does not fight the scripted sky.
11. **Graphics Options.** With Graphics Options 0.10.3 or later, Height Fog and Volumetric Clouds on, use Set Weather to go from Clear to Thunderstorm to Fog. Clear keeps the stock height fog. Thunderstorm thickens it and turns it grey. Fog settles a thick white layer low over the ground and valleys, with the hilltops above it, the volumetric clouds go from broken to overcast to medium, and the log's "Graphics Options atmosphere" line follows. In the snow the fog turns white, in the desert warm.
12. **Cheats.** Press F6 in gameplay (or hold RB and press D-pad Left) and open Panau Weather. Move with the arrow keys or the D-pad, change values with Left and Right, Enter or A to choose, Backspace or B to go back. Set Time to 22:00: the clock jumps to night. Set Weather to Rain: rain starts within a few seconds and stays past the next change time. Set it back to Cycle: the cycle picks a new weather. Freeze Time On stops the clock, Time Speed 60x moves the sun across the sky in a few minutes. Force Biome Snow turns the lighting white anywhere. Set Weather holds the exact weather anywhere: Snowfall in the jungle snows, Sandstorm in the grassland is dusty beige. Check the Mods menu no longer has a Cheats group.
13. **Test Tour.** Stand somewhere open, away from trees and roofs: the game stops rain and snow under cover. Open the cheat menu, Panau Weather, Test Tour and choose Start Quick Tour, then close the menu. A toast shows each step, "Tour 3/36: Overcast, Temperate, 13:00", about every 9 s, the clock stays frozen, and a final toast names the folder. The shots are in `JC2AssetComposition\Captures\Tour-<date>-<time>` in the game folder: per step `NNN-Weather-Biome-HHMM.png` (3D image without HUD), `...-output.png` (the presented frame with HUD as an SDR display shows it) and, with HDR on, `...-hdr.png` (16-bit HDR10), `index.csv` with the step, weather, biome, hour and the values written, and `tour.json` with the game and mod versions and settings. Quick takes about 6 minutes, Full about 11. Step toasts may show in the output shots. Choose Stop Tour to stop early: the hour, weather and surroundings return to how they were before the tour, and the log reads "Test Tour restored ...". Reopen the cheat menu during the tour: it opens on Test Tour with only the step line, Stop Tour and Back, the step line follows the tour, and Back closes the menu. After the tour ends or stops, the start rows return and the menu opens on the main page again. Choose Start Quick Tour again after it ends to run it again.
14. **Vanilla.** Set Weather Cycle and Biome Lighting to Vanilla, Heat Shimmer Off, and Day and Night Length to Vanilla. The sky, fog and clock match the unmodified game. With Graphics Options, the log shows "Graphics Options atmosphere: stock." and Graphics Options logs "Another mod restored the stock atmosphere."

Report the log if "The weather update faulted" appears, the sky turns black or white, or the fog never changes.
