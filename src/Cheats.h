#pragma once

namespace cheats {

/// <summary>Cheats chosen on the Panau Weather page of the Asset Composition cheat menu.</summary>
/// <remarks>weather is a weather::Kind index, or -1 to follow the cycle. biome is a weather::Biome index, or -1 to
/// survey the surroundings. speed multiplies the clock rate.</remarks>
struct Values
{
    int weather{-1}, biome{-1};
    bool freeze{};
    float speed{1};
};

using Log = void (*)(const char* line);

/// <summary>Adds the Panau Weather page to the cheat menu. Each change is logged through log.</summary>
/// <remarks>Needs Asset Composition 0.21.0. Call once.</remarks>
bool Register(Log log);

/// <summary>Returns the cheats currently chosen.</summary>
Values Current();

/// <summary>Returns the tour::Mode index chosen since the last call and clears it, or -1 when there is none.</summary>
int TakeTour();

/// <summary>Shows a running tour's step on the Test Tour page and locks the cheat menu to it.</summary>
/// <remarks>Null ends the tour: the page shows the start rows again and the lock is released.</remarks>
void ShowTour(const char* step);

/// <summary>Returns true once after Set Weather or Set Time is chosen, and clears it.</summary>
/// <remarks>The weather and hour chosen are visible to Current and TakeHour before this returns true.</remarks>
bool TakeInstant();

/// <summary>Sets the clock to an hour on its next tick.</summary>
void RequestHour(float hour);

/// <summary>Returns the hour last requested and clears it, or -1 when there is none.</summary>
float TakeHour();
}
