#pragma once

#include "Weather.h"

namespace weather {

/// <summary>Hours in each weather set of a colour table: 00:00 to 24:00 inclusive.</summary>
constexpr int kHours = 25;
/// <summary>Colour table rows: the clear, rain and snow sets of kHours rows each.</summary>
constexpr int kRows = 3 * kHours;

/// <summary>One fog parameter block, as JC2 stores it per time of day and weather.</summary>
/// <remarks>
/// color is a multiplier the game leaves at 1. start and end are distances in metres, density the extinction per
/// metre, height and range the altitude band in metres. Field meanings are read from their stock values in the
/// LandscapeEffect settings and the blend at 0xA432D0.
/// </remarks>
struct Fog
{
    float color[4];
    float start, end, density, height, range;
};
static_assert(sizeof(Fog) == 0x24);

/// <summary>Fog blocks in game order.</summary>
enum FogSet { Day, Night, RainDay, RainNight, SnowDay, SnowNight, FogSets };

inline float Luma(float r, float g, float b)
{
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

/// <summary>Writes a colour table tinted for a look.</summary>
/// <param name="stock">Stock table, kRows RGBA rows.</param>
/// <param name="out">Table to write, kRows RGBA rows. Alpha is copied.</param>
/// <remarks>Clear rows move towards the rain rows by gloom and towards the snow rows by snowSky. Every row is then
/// tinted and moved towards the veil hue by whiten.</remarks>
inline void TintColors(const float* stock, float* out, const Look& look)
{
    const float gloom = std::clamp(look.gloom, 0.0f, 1.0f), snowSky = std::clamp(look.snowSky, 0.0f, 1.0f);
    const float whiten = std::clamp(look.whiten, 0.0f, 1.0f);
    for (int row = 0; row < kRows; ++row)
    {
        const float* source = stock + row * 4;
        float c[3]{source[0], source[1], source[2]};
        if (row < kHours)
        {
            const float* rain = stock + (row + kHours) * 4;
            const float* snow = stock + (row + 2 * kHours) * 4;
            for (int i = 0; i < 3; ++i)
            {
                c[i] += (rain[i] - c[i]) * gloom;
                c[i] += (snow[i] - c[i]) * snowSky;
            }
        }
        c[0] *= look.tint.r;
        c[1] *= look.tint.g;
        c[2] *= look.tint.b;
        // The veil hue at the colour's own brightness, lifted a little so distant snow reads bright.
        const float white = std::min(1.0f, Luma(c[0], c[1], c[2]) * 1.25f + 0.04f);
        const float veilLuma = std::max(1e-3f, Luma(look.veil.r, look.veil.g, look.veil.b));
        const float veil[3]{look.veil.r / veilLuma, look.veil.g / veilLuma, look.veil.b / veilLuma};
        float* target = out + row * 4;
        for (int i = 0; i < 3; ++i)
            target[i] = std::clamp(c[i] + (white * veil[i] - c[i]) * whiten, 0.0f, 4.0f);
        target[3] = source[3];
    }
}

/// <summary>Top of the ground fog layer above the camera, and its depth, in metres.</summary>
/// <remarks>The game's fog thickens below height and fades out over range above it, so a low height with a short
/// range keeps the fog near the ground.</remarks>
constexpr float kGroundFogTop = 40.0f, kGroundFogRange = 160.0f;

/// <summary>Writes the fog blocks for a look.</summary>
/// <param name="cameraHeight">Camera altitude in metres. The ground fog layer sits around it.</param>
/// <remarks>Day and night move towards their rain blocks by gloom and towards their snow blocks by snowSky, then
/// every block takes the density and distance multipliers and moves its layer towards the camera by ground. Density
/// stays at or below 0.05 and the end distance at or above 250 m.</remarks>
inline void ScaleFog(const Fog (&stock)[FogSets], Fog (&out)[FogSets], const Look& look, float cameraHeight)
{
    const float ground = std::clamp(look.ground, 0.0f, 1.0f);
    const float gloom = std::clamp(look.gloom, 0.0f, 1.0f), snowSky = std::clamp(look.snowSky, 0.0f, 1.0f);
    const auto mix = [](const Fog& a, const Fog& b, float t) {
        Fog f = a;
        f.start += (b.start - a.start) * t;
        f.end += (b.end - a.end) * t;
        f.density += (b.density - a.density) * t;
        f.height += (b.height - a.height) * t;
        f.range += (b.range - a.range) * t;
        return f;
    };
    for (int set = 0; set < FogSets; ++set)
    {
        Fog f = stock[set];
        if (set == Day || set == Night)
        {
            f = mix(f, stock[set + RainDay], gloom);
            f = mix(f, stock[set + SnowDay], snowSky);
        }
        f.density = std::min(0.05f, f.density * look.fogDensity);
        f.end = std::max(250.0f, f.end * look.fogDistance);
        if (f.start > 0)
            f.start = std::min(f.start * look.fogDistance, f.end * 0.5f);
        f.height += (cameraHeight + kGroundFogTop - f.height) * ground;
        f.range += (kGroundFogRange - f.range) * ground;
        out[set] = f;
    }
}
}
