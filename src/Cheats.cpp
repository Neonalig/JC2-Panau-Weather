#include <Windows.h>
#include "Cheats.h"
#include "Weather.h"
#include <atomic>
#include <cstdio>

namespace cheats {
namespace
{
std::atomic<float> pendingHour{-1.0f};
int lastHour{-2}, lastTour{-2};
Values last;

int Value(const std::filesystem::path& ini, const wchar_t* key, int fallback, int low, int high)
{
    const int value = static_cast<int>(GetPrivateProfileIntW(L"General", key, fallback, ini.c_str()));
    return value < low || value > high ? fallback : value;
}
}

Values Read(const std::filesystem::path& ini, const std::function<void(const char*)>& log)
{
    Values next;
    next.weather = Value(ini, L"SetWeather", -1, -1, weather::kKinds - 1);
    next.biome = Value(ini, L"ForceBiome", -1, -1, weather::kBiomes - 1);
    next.freeze = Value(ini, L"FreezeTime", 0, 0, 1) != 0;
    next.speed = static_cast<float>(Value(ini, L"TimeSpeed", 1, 1, 600));
    const int hour = Value(ini, L"SetTime", -1, -1, 23);
    const int tour = Value(ini, L"TestTour", 0, 0, 2);

    char line[96];
    if (lastHour != -2 && hour != lastHour && hour >= 0)
    {
        pendingHour = static_cast<float>(hour);
        std::snprintf(line, sizeof(line), "Cheat: Set Time to %02d:00.", hour);
        log(line);
    }
    lastHour = hour;
    if (lastTour != -2 && tour != lastTour)
    {
        next.tour = tour;
        constexpr const char* tours[]{"Off", "Quick", "Full"};
        std::snprintf(line, sizeof(line), "Cheat: Test Tour %s.", tours[tour]);
        log(line);
    }
    lastTour = tour;
    if (next.weather != last.weather)
    {
        std::snprintf(line, sizeof(line), "Cheat: Set Weather to %s.", next.weather < 0 ? "Cycle" :
            weather::KindName(static_cast<weather::Kind>(next.weather)));
        log(line);
    }
    if (next.biome != last.biome)
    {
        std::snprintf(line, sizeof(line), "Cheat: Force Biome to %s.", next.biome < 0 ? "Off" :
            weather::BiomeName(static_cast<weather::Biome>(next.biome)));
        log(line);
    }
    if (next.freeze != last.freeze)
        log(next.freeze ? "Cheat: Freeze Time on." : "Cheat: Freeze Time off.");
    if (next.speed != last.speed)
    {
        std::snprintf(line, sizeof(line), "Cheat: Time Speed x%.0f.", next.speed);
        log(line);
    }
    last = next;
    return next;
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
