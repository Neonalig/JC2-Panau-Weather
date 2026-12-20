#include <Windows.h>
#include "Cheats.h"
#include "JC2Cheats.h"
#include "Weather.h"
#include <atomic>
#include <cstdio>
#include <iterator>

namespace cheats {
namespace
{
std::atomic<float> pendingHour{-1.0f};
std::atomic<int> weatherChoice{-1}, biomeChoice{-1}, speedChoice{}, tourChoice{-1}, shownHour{12};
std::atomic<bool> frozen{};
Log logLine{};
constexpr float kSpeeds[]{1, 10, 60};
constexpr const char* kSpeedLabels[]{"1x", "10x", "60x"};

void Write(const char* format, const char* value)
{
    char line[96];
    std::snprintf(line, sizeof(line), format, value);
    logLine(line);
}

std::int32_t __cdecl GetWeather(void*) { return weatherChoice + 1; }
void __cdecl SetWeather(void*, std::int32_t value)
{
    weatherChoice = value - 1;
    Write("Cheat: Set Weather to %s.", value ? weather::KindName(static_cast<weather::Kind>(value - 1)) : "Cycle");
}

std::int32_t __cdecl GetBiome(void*) { return biomeChoice + 1; }
void __cdecl SetBiome(void*, std::int32_t value)
{
    biomeChoice = value - 1;
    Write("Cheat: Force Biome to %s.", value ? weather::BiomeName(static_cast<weather::Biome>(value - 1)) : "Off");
}

std::int32_t __cdecl GetFreeze(void*) { return frozen ? 1 : 0; }
void __cdecl SetFreeze(void*, std::int32_t value)
{
    frozen = value != 0;
    logLine(value ? "Cheat: Freeze Time on." : "Cheat: Freeze Time off.");
}

std::int32_t __cdecl GetSpeed(void*) { return speedChoice; }
void __cdecl SetSpeed(void*, std::int32_t value)
{
    speedChoice = value;
    Write("Cheat: Time Speed %s.", kSpeedLabels[value]);
}

float __cdecl GetHour(void*) { return static_cast<float>(shownHour.load()); }
void __cdecl SetHour(void*, float value)
{
    shownHour = static_cast<int>(value);
    pendingHour = value;
    char line[48];
    std::snprintf(line, sizeof(line), "Cheat: Set Time to %02d:00.", shownHour.load());
    logLine(line);
}

void __cdecl StartTour(void* mode)
{
    constexpr const char* names[]{"Off", "Quick", "Full"};
    const auto index = static_cast<int>(reinterpret_cast<std::intptr_t>(mode));
    tourChoice = index;
    Write("Cheat: Test Tour %s.", names[index]);
}
}

bool Register(Log log)
{
    logLine = log;
    static const char* weathers[weather::kKinds + 1]{"Cycle"};
    static const char* biomes[weather::kBiomes + 1]{"Off"};
    for (int i = 0; i < weather::kKinds; ++i)
        weathers[i + 1] = weather::KindName(static_cast<weather::Kind>(i));
    for (int i = 0; i < weather::kBiomes; ++i)
        biomes[i + 1] = weather::BiomeName(static_cast<weather::Biome>(i));

    using jc2::CheatKind;
    const auto page = jc2::AddCheatPage("jc2.panau-weather", "Panau Weather");
    if (!page)
        return false;
    const jc2::CheatItemV1 items[]{
        {CheatKind::Number, "Set Time", nullptr, nullptr, nullptr, nullptr, nullptr, 0, GetHour, SetHour, 0, 23, 1,
         "%02.0f:00"},
        {CheatKind::Choice, "Set Weather", nullptr, nullptr, GetWeather, SetWeather, weathers, static_cast<std::uint32_t>(std::size(weathers))},
        {CheatKind::Toggle, "Freeze Time", nullptr, nullptr, GetFreeze, SetFreeze},
        {CheatKind::Choice, "Time Speed", nullptr, nullptr, GetSpeed, SetSpeed, kSpeedLabels, static_cast<std::uint32_t>(std::size(kSpeedLabels))},
        {CheatKind::Choice, "Force Biome", nullptr, nullptr, GetBiome, SetBiome, biomes, static_cast<std::uint32_t>(std::size(biomes))},
    };
    bool added = true;
    for (const auto& item : items)
        added = jc2::AddCheat(page, item) && added;
    const auto tour = jc2::AddCheatPage("jc2.panau-weather", "Test Tour", page);
    added = tour && added;
    const jc2::CheatItemV1 tours[]{
        {CheatKind::Action, "Start Quick Tour", reinterpret_cast<void*>(1), StartTour},
        {CheatKind::Action, "Start Full Tour", reinterpret_cast<void*>(2), StartTour},
        {CheatKind::Action, "Stop Tour", reinterpret_cast<void*>(0), StartTour},
    };
    for (const auto& item : tours)
        added = tour && jc2::AddCheat(tour, item) && added;
    return added;
}

Values Current()
{
    return {weatherChoice, biomeChoice, frozen, kSpeeds[speedChoice]};
}

int TakeTour()
{
    return tourChoice.exchange(-1);
}

void RequestHour(float hour)
{
    pendingHour = hour;
}

float TakeHour()
{
    return pendingHour.exchange(-1.0f);
}
}
