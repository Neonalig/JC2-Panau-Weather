# Panau Weather

Install Asset Composition 0.16.0 or later and deploy the ZIP through Vortex. Open **Mods** in the main or pause menu and choose Panau Weather. Settings apply when you resume play. Settings are saved per profile.

Keep Asset Composition's Tamper Checks disabled (the default). Panau Weather patches the clock tick call at 0x781E69, the environment update call at 0xA75314 and the day cycle event handler. A call site another mod hooked first is chained, and the log names it.

## Test

Enable Diagnostic Logging. `JC2PanauWeather.log` in the game folder records:

- the version, the settings, "Hooked the clock tick and the environment update.", "Hooked the day cycle event." and "Registered the heat shimmer pass."
- on the first frame, "Found Graphics Options..." or "Graphics Options 0.10.0 or later is not loaded..."
- "Took the stock sky colours and fog." with the stock day fog values, after the world loads
- "Weather starts as ..." and "Weather X to Y over N s in Biome." at each change
- holds: "A mission or cutscene set the weather...", "Cloud cover set to ... by the game..." and "Weather cycle resumes..."
- every 10 s: clock time and rate, camera position, dominant biome and the share of each, weather and transition progress, seconds to the next change, and the cover, rain, snow, gloom, fog and light values written, and the Graphics Options atmosphere sent
- "Cheat: ..." for each cheat applied
- "Drew the first heat shimmer frame..." the first time the shimmer draws

Check in game:

1. **Clock.** Note the clock time in the log at two reports a few minutes apart. With the defaults, a game hour takes about 2.3 minutes in the day (3.5 minutes at 06:00-07:00 and 17:00-18:00) and 1.25 minutes at night. A full day and night takes about 45 minutes.
2. **Night.** Wait for 18:00. Night lasts about 15 real minutes. Set Night Length to Vanilla: the next night lasts about 8.
3. **Weather changes.** Set Weather Length to 5 minutes and Bad Weather to Often. Within 10 minutes the log shows at least one change, and the sky, fog and rain follow it over 1-2 minutes.
4. **Rain and thunder.** In the jungle or grassland, wait for Rain or Thunderstorm. Rain falls everywhere, not only under dense clouds. The sky and fog turn grey and the sun dims. Thunderstorm brings lightning.
5. **Snow.** Fly to the snowy mountains in the north. The log's dominant biome reads Snow. During Rain, Thunderstorm, Snowfall or Blizzard, snow falls. In any weather the distance is whiter and the fog thicker than in the south.
6. **Desert.** Fly to the desert. The log reads Desert. The haze is warm. Between 10:00 and 17:00 under a clear sky, distant terrain and the horizon ripple. Heat Shimmer Strong makes it obvious, Off removes it. A Sandstorm turns the air orange-brown and close.
7. **Fog.** Load a save at dawn or wait for Fog. Visibility drops to a few hundred metres and the sky turns pale.
8. **Biome blend.** Fly from the jungle into the snow. The lighting fades over about 10 s, with no sudden jump at the border.
9. **Missions.** Start a mission or cutscene with set weather. The log shows the hold, and the cycle does not fight the scripted sky.
10. **Graphics Options.** With Graphics Options 0.10.0 or later, Height Fog and Volumetric Clouds on, use Set Weather to go from Clear to Thunderstorm to Fog. The height fog thickens and turns grey, the volumetric clouds go from broken to overcast to medium, and the log's "Graphics Options atmosphere" line follows. In the snow the fog turns white, in the desert warm.
11. **Cheats.** Open Mods, Panau Weather, Cheats. Set Time to 22:00 and resume: the clock jumps to night. Set Weather to Rain: rain starts within a few seconds and stays past the next change time. Set it back to Cycle: the cycle picks a new weather. Freeze Time On stops the clock, Time Speed 60x moves the sun across the sky in a few minutes. Force Biome Snow turns the lighting white anywhere. To set the same hour twice, choose Keep, resume, then choose the hour again.
12. **Vanilla.** Set Weather Cycle and Biome Lighting to Vanilla, Heat Shimmer Off, and Day and Night Length to Vanilla. The sky, fog and clock match the unmodified game. With Graphics Options, the log shows "Graphics Options atmosphere: stock." and Graphics Options logs "Another mod restored the stock atmosphere."

Report the log if "The weather update faulted" appears, the sky turns black or white, or the fog never changes.
