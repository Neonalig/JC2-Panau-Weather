#include <Windows.h>
#include "Cheats.h"
#include "JC2Cheats.h"
#include "Weather.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <iterator>

namespace cheats {
namespace
{
std::atomic<float> pendingHour{-1.0f};
std::atomic<int> weatherChoice{-1}, biomeChoice{-1}, speedChoice{}, tourChoice{-1}, shownHour{12};
std::atomic<bool> frozen{}, instant{};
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
    instant = true;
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
    instant = true;
    char line[48];
    std::snprintf(line, sizeof(line), "Cheat: Set Time to %02d:00.", shownHour.load());
    logLine(line);
}

SRWLOCK tourLock = SRWLOCK_INIT;
char tourStep[96]{};
std::atomic<bool> touring{};
std::uint32_t tourPage{};

std::int32_t __cdecl Idle(void*) { return touring ? 0 : 1; }
std::int32_t __cdecl Touring(void*) { return touring ? 1 : 0; }

const char* __cdecl TourStep(void*)
{
    thread_local char copy[sizeof(tourStep)];
    AcquireSRWLockShared(&tourLock);
    std::memcpy(copy, tourStep, sizeof(copy));
    ReleaseSRWLockShared(&tourLock);
    return copy;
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
    tourPage = tour;
    const auto row = [](jc2::CheatKind kind, const char* label, std::intptr_t mode, std::int32_t(__cdecl* visible)(void*)) {
        jc2::CheatItemV2 item{};
        item.kind = kind;
        item.label = label;
        item.user = reinterpret_cast<void*>(mode);
        item.action = kind == jc2::CheatKind::Action ? StartTour : nullptr;
        item.visible = visible;
        return item;
    };
    auto status = row(CheatKind::Info, "Starting", 0, Touring);
    status.text = TourStep;
    const jc2::CheatItemV2 tours[]{
        row(CheatKind::Action, "Start Quick Tour", 1, Idle),
        row(CheatKind::Action, "Start Full Tour", 2, Idle),
        status,
        row(CheatKind::Action, "Stop Tour", 0, Touring),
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

void ShowTour(const char* step)
{
    AcquireSRWLockExclusive(&tourLock);
    strncpy_s(tourStep, step ? step : "", _TRUNCATE);
    ReleaseSRWLockExclusive(&tourLock);
    if (touring.exchange(step != nullptr) == (step != nullptr) || !tourPage)
        return;
    // A compact page keeps the world in view while the tour runs.
    jc2::SetCheatPageCompact(tourPage, step != nullptr);
    if (step)
        jc2::LockCheatPage(tourPage);
    else
        jc2::UnlockCheatPage(tourPage);
}

void RequestHour(float hour)
{
    pendingHour = hour;
}

bool TakeInstant()
{
    return instant.exchange(false);
}

float TakeHour()
{
    return pendingHour.exchange(-1.0f);
}
}
