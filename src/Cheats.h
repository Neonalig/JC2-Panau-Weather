#pragma once

#include <filesystem>
#include <functional>

// TODO: Move the cheats to an Asset Composition cheat menu once it hosts a page per mod, then drop the Cheats group
// from jc2.panau-weather.jc2settings.json.
namespace cheats {

/// <summary>Cheats chosen in the Cheats settings group.</summary>
/// <remarks>weather is a weather::Kind index, or -1 to follow the cycle. biome is a weather::Biome index, or -1 to
/// survey the surroundings. speed multiplies the clock rate.</remarks>
struct Values
{
    int weather{-1}, biome{-1};
    bool freeze{};
    float speed{1};
};

/// <summary>Reads the cheats from the settings file and logs each one that changed.</summary>
/// <remarks>Set Time applies once when its value changes. The first read only records it.</remarks>
Values Read(const std::filesystem::path& ini, const std::function<void(const char*)>& log);

/// <summary>Returns the hour Set Time last chose and clears it, or -1 when there is none.</summary>
float TakeHour();
}
