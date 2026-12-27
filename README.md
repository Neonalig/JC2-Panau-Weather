# Panau Weather

![Panau Weather](artwork/cover.png)

Snow falls in the northern mountains, sandstorms cross the desert and thunderstorms roll over the jungle. Fog is three times as likely from 04:00 to 09:00. The cycle respects mission and cutscene weather for ten minutes.

[Graphics Options](https://github.com/Neonalig/JC2-Graphics-Options) can match its height fog, clouds, sky haze, precipitation and sea state to the weather and biome.

## Settings

| Setting | Effect |
| --- | --- |
| Weather Cycle | Varied (default) or Vanilla. Varied picks clear, cloudy, overcast, rain, thunderstorm, fog, snowfall, blizzard or sandstorm by the biome's odds. |
| Bad Weather | Rare, Normal (default) or Often. Scales the odds of everything but clear and cloudy. |
| Weather Length | 5, 10 (default) or 20 minutes on average. |
| Weather Transition | Instant, 10, 30, 60 (default) or 120 seconds per change in the weather cycle. Clouds build before rain starts and rain stops before they clear. Set Weather, Set Time and the Test Tour switch at once. |
| Biome Lighting | Enabled (default) or Vanilla. In overcast and bad weather, snow gets white haze, desert warm haze and jungle humid haze. Panau City keeps a faint smog colour. Clear and Cloudy keep the stock distance everywhere. |
| Heat Shimmer | Off, Subtle (default) or Strong. Distant desert air ripples from 09:00 to 18:00 under a clear sky. |
| Day Length | Real minutes from 06:00 to 18:00. Vanilla (about 42), 20, 30 (default), 45 or 60. |
| Night Length | Real minutes from 18:00 to 06:00. Vanilla (about 8), 10, 15 (default), 20 or 30. |

## Weather controls

Open the [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) cheat menu with F6 or RB + D-pad Left. **Set Weather** holds your choice across biomes until you choose Cycle. Set Time changes the hour immediately. Freeze Time, Time Speed and Force Biome stay active until you turn them off.

**Test Tour** captures each weather condition at several times of day. Quick takes about three minutes and Full about five. Stop Tour restores the time, weather cycle and surroundings.

See [weather odds and tour captures](WEATHER.md).

## Installation

Requires Steam Just Cause 2, a Win32 ASI loader and [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition). Install and deploy the ZIP through Vortex. Open **Mods > Panau Weather** in the main or pause menu. Changes apply when you resume.

- [Installation and testing](INSTALL.md)
- [Find Just Cause 2 mods on Nexus Mods](https://www.nexusmods.com/games/justcause2/mods)
- [Download Vortex](https://www.nexusmods.com/site/mods/1)
- [MIT license](LICENSE)

## Build

Keep [Asset Composition](https://github.com/Neonalig/JC2-Asset-Composition) and [Vortex Extension](https://github.com/Neonalig/JC2-Vortex-Extension) beside this repository. Run from the parent folder with PowerShell 7.4+, Node.js, CMake and Visual Studio's Win32 C++ tools.

```powershell
& './Vortex Extension/build-fomods.ps1' -Project 'Panau Weather'
```

The ZIP goes in `releases/`.

Just Cause 2 © 2010 Square Enix Ltd. Developed by Avalanche Studios. All game assets, trademarks and other third-party materials belong to their respective owners. This unofficial project is not affiliated with or endorsed by Square Enix or Avalanche Studios.
