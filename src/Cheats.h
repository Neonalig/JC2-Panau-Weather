#pragma once

#include <filesystem>
#include <functional>

// TODO: Move the cheats to an Asset Composition cheat menu once it hosts a page per mod, then drop the Cheats group
// from jc2.panau-weather.jc2settings.json.
namespace cheats {

/// <summary>Cheats chosen in the Cheats settings group.</summary>
/// <remarks>weather is a weather::Kind index, or -1 to follow the cycle. biome is a weather::Biome index, or -1 to
/// survey the surroundings. speed multiplies the clock rate. tour is the tour::Mode chosen when its value changed
/// since the last read, or -1 when it did not.</remarks>
struct Values
{
    int weather{-1}, biome{-1};
    bool freeze{};
    float speed{1};
    int tour{-1};
};

/// <summary>Reads the cheats from the settings file and logs each one that changed.</summary>
/// <remarks>Set Time and Test Tour apply once when their value changes. The first read only records them.</remarks>
Values Read(const std::filesystem::path& ini, const std::function<void(const char*)>& log);

/// <summary>Sets the clock to an hour on its next tick.</summary>
void RequestHour(float hour);

/// <summary>Returns the hour last requested and clears it, or -1 when there is none.</summary>
float TakeHour();
}
