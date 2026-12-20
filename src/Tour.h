#pragma once

#include "Weather.h"
#include <cstdio>
#include <string>
#include <vector>

// TODO: Move the Test Tour to the Asset Composition cheat menu with the other cheats.
namespace tour {

/// <summary>One shot of the Test Tour: a weather held in a forced biome at a set hour.</summary>
struct Step
{
    weather::Kind kind;
    weather::Biome biome;
    int hour;
};

/// <summary>Test Tour lengths, in the order of the TestTour setting.</summary>
enum class Mode { Off, Quick, Full };

/// <summary>Seconds each step holds before its shot, and the longest wait for the shot to be saved.</summary>
/// <remarks>The hold lets rain and snow particles fill the air after the switch.</remarks>
constexpr float kSettleSeconds = 8.0f, kCaptureTimeout = 5.0f;

/// <summary>Returns the file name of a step's shots without the extension, such as 003-Overcast-Temperate-1300.</summary>
/// <param name="index">Zero-based step index.</param>
inline std::wstring ShotStem(size_t index, const Step& step)
{
    wchar_t name[96];
    std::swprintf(name, 96, L"%03zu-%hs-%hs-%02d00", index + 1, weather::KindName(step.kind),
        weather::BiomeName(step.biome), step.hour);
    return name;
}

/// <summary>Returns the biome a weather type belongs to.</summary>
inline weather::Biome HomeBiome(weather::Kind kind)
{
    switch (kind)
    {
    case weather::Kind::Snowfall:
    case weather::Kind::Blizzard: return weather::Biome::Snow;
    case weather::Kind::Sandstorm: return weather::Biome::Desert;
    default: return weather::Biome::Temperate;
    }
}

/// <summary>Returns the steps of a tour.</summary>
/// <remarks>Quick shoots each weather in its own biome at 13:00, 08:00, 19:00 and 00:00. Full adds every other biome
/// at 13:00. Steps run hour by hour so the sun moves as little as possible.</remarks>
inline std::vector<Step> Steps(Mode mode)
{
    std::vector<Step> steps;
    if (mode == Mode::Off)
        return steps;
    constexpr int hours[]{13, 8, 19, 0};
    for (const int hour : hours)
    {
        for (int k = 0; k < weather::kKinds; ++k)
        {
            const auto kind = static_cast<weather::Kind>(k);
            const auto home = HomeBiome(kind);
            steps.push_back({kind, home, hour});
            if (mode != Mode::Full || hour != 13)
                continue;
            for (int b = 0; b < weather::kBiomes; ++b)
                if (static_cast<weather::Biome>(b) != home)
                    steps.push_back({kind, static_cast<weather::Biome>(b), hour});
        }
    }
    return steps;
}
}
