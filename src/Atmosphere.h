#pragma once

#include "GraphicsOptionsAtmosphere.h"
#include "Weather.h"
#include <cmath>
#include <iterator>

namespace weather {

/// <summary>Returns the light the fog colour is lit by at an hour, following the stock sky: full by day, warm at
/// dawn and dusk, dim blue at night.</summary>
/// <param name="hour">Clock hour, 0 to 24.</param>
inline Color FogLight(float hour)
{
    constexpr Color night{0.10f, 0.12f, 0.18f}, warm{0.75f, 0.55f, 0.42f}, day{1, 1, 1};
    constexpr struct
    {
        float hour;
        Color light;
    } keys[]{{0, night}, {5, night}, {6.2f, warm}, {8, day}, {17, day}, {18.5f, warm}, {20, night}, {24, night}};
    const float h = std::fmod(std::fmod(hour, 24.0f) + 24.0f, 24.0f);
    for (size_t i = 1; i < std::size(keys); ++i)
        if (h <= keys[i].hour)
            return Lerp(keys[i - 1].light, keys[i].light, (h - keys[i - 1].hour) / (keys[i].hour - keys[i - 1].hour));
    return night;
}

/// <summary>Returns the Graphics Options atmosphere for a look.</summary>
/// <param name="weather">False lets the volumetric clouds, precipitation and sea follow the game's rain.</param>
/// <param name="heat">Desert heat, 0 to 1: the hot hours of the day times the desert share. Raises the haze under a
/// clear sky by up to 15%.</param>
/// <param name="washed">Recent rain, 0 to 1. Lowers the haze.</param>
/// <param name="windX">World x of the direction the wind blows towards.</param>
/// <param name="windZ">World z of the direction the wind blows towards.</param>
/// <param name="instant">True shows the values on the next frame instead of letting Graphics Options ease them in.</param>
/// <param name="hour">Clock hour. The fog colour is lit by FogLight for it.</param>
/// <remarks>The height fog density follows the game fog's density and distance multipliers together, up to five
/// times thicker with full ground fog. Ground fog also lowers the fog height to 0.15 of stock. Sand is the snow share
/// that dust turns into blowing sand.</remarks>
inline GraphicsOptionsAtmosphereV4 AtmosphereFor(const Look& look, bool weather, float heat, float washed,
                                                 float windX = 0.8f, float windZ = 0.6f, bool instant = false,
                                                 float hour = 12.0f)
{
    GraphicsOptionsAtmosphereV4 out{sizeof(out)};
    out.flags = instant ? GRAPHICS_OPTIONS_ATMOSPHERE_INSTANT : 0u;
    const float ground = std::clamp(look.ground, 0.0f, 1.0f);
    out.fogDensity = std::clamp(std::sqrt(look.fogDensity / std::max(0.05f, look.fogDistance)) * (1.0f + 4.0f * ground),
        0.0f, 50.0f);
    out.fogHeight = 1.0f - 0.85f * ground;
    const Color fog = look.air.fog * FogLight(hour);
    out.fogColor[0] = fog.r;
    out.fogColor[1] = fog.g;
    out.fogColor[2] = fog.b;
    out.fogColorWeight = std::clamp(look.air.fogWeight, 0.0f, 1.0f);
    out.cloudCoverage = weather ? std::clamp(look.air.clouds, 0.0f, 1.0f) : -1.0f;
    const float snow = std::clamp(look.snow, 0.0f, 1.0f), dust = std::clamp(look.dust, 0.0f, 1.0f);
    out.precipitation = weather ? std::clamp(look.rain, 0.0f, 1.0f) : -1.0f;
    out.snowShare = snow * (1 - dust);
    out.dustShare = snow * dust;
    out.windSpeed = weather ? std::max(0.0f, look.air.wind) : -1.0f;
    out.windDirection[0] = windX;
    out.windDirection[1] = windZ;
    const float sun = 1.0f - std::clamp(look.gloom * 1.5f, 0.0f, 1.0f);
    out.haze = std::clamp(look.air.haze * (1.0f + 0.15f * std::clamp(heat, 0.0f, 1.0f) * sun) *
        (1.0f - 0.35f * std::clamp(washed, 0.0f, 1.0f)), 0.0f, 10.0f);
    return out;
}
}
