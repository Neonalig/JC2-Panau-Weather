#include <Windows.h>
#include "Atmosphere.h"
#include "Cheats.h"
#include "JC2Callbacks.h"
#include "JC2GameplayPatches.h"
#include "JC2Handlers.h"
#include "JC2Logging.h"
#include "JC2Settings.h"
#include "JC2Startup.h"
#include "Lighting.h"
#include "Shimmer.h"
#include "Weather.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <random>

namespace
{
using namespace weather;

// Clock object (0x8FA2C0): hour of day at +0x20, time scale at +0x24. Its tick (0x8A6B90) is called once per frame.
constexpr DWORD ClockVa = 0x1191154, ClockTickVa = 0x8A6B90, ClockTickSite = 0x781E69;
constexpr DWORD ClockHour = 0x20, ClockScale = 0x24;
// Landscape manager: environment at +0x2C. The environment update (0xA472F0) runs the sky, weather and gradient
// colours once per frame.
constexpr DWORD GameWorldVa = 0x1191C48, Environment = 0x2C, EnvironmentUpdateVa = 0xA472F0;
constexpr DWORD EnvironmentSite = 0xA75314;
// Environment: sun light multiplier (RGBA, 1 in stock) at +0x214, weather at +0x4CC, and the clear, rain and snow
// gradient tables for sky, fog and cloud colours from +0x660, 75 RGBA rows each.
constexpr DWORD EnvironmentLight = 0x214, EnvironmentWeather = 0x4CC, EnvironmentColors = 0x660;
constexpr DWORD ColorTableBytes = kRows * 16;
constexpr int ColorTables = 4;
// Weather: fog blocks at +0xE4, precipitation at +0x204, cloud cover at +0x85C, cover transition flag at +0x876.
// Precipitation: intensity at +0x48, storm at +0x4C, snow share at +0x50. The weather update keeps those three when
// the byte at +0x5D is set.
constexpr DWORD WeatherFog = 0xE4, WeatherPrecipitation = 0x204, WeatherCover = 0x85C, WeatherTransition = 0x876;
constexpr DWORD PrecipitationIntensity = 0x48, PrecipitationStorm = 0x4C, PrecipitationSnow = 0x50;
constexpr DWORD PrecipitationOverride = 0x5D;
// Climate map: band (b >> 3) & 7 is 0 temperate, 1 snow, 2 desert, 3 jungle.
constexpr DWORD ClimateMapVa = 0x1381AF8, ClimateAtVa = 0xA5EB50;
// Camera manager: active camera at +0x10, world matrix at +0x24.
constexpr DWORD CameraWorldVa = 0x11919F4, Camera = 0x10, CameraTranslation = 0x24 + 0x30;
// CDayCycle, the world-data event that sets the hour, time scale and cloud cover for missions and cutscenes.
constexpr DWORD DayCycleSlotVa = 0xE4DB20, DayCycleVa = 0x82BFE0;

/// Panau City district centres, x and z.
constexpr float CityPoints[][2]{{-10307.2f, -3048.4f}, {-15315.6f, -2818.9f}, {-12686.0f, -884.2f},
                                {-12667.9f, -4854.6f}};

constexpr float ScriptedHold = 600.0f, ExternalHold = 20.0f;

BYTE* game{};
jc2::logging::Live logFile;
jc2::LiveSettings liveSettings{"jc2.panau-weather"};
std::filesystem::path ini;

struct Options
{
    bool weather{true}, lighting{true};
    float badWeather{1}, weatherMinutes{10}, shimmer{1.5f};
    int dayMinutes{30}, nightMinutes{15};
    ClockRates rates;
    bool customClock{true};
    cheats::Values cheats;
} options;

template<class T>
T At(DWORD va)
{
    return reinterpret_cast<T>(game + (va - 0x400000));
}

template<class T>
T& Field(BYTE* base, DWORD offset)
{
    return *reinterpret_cast<T*>(base + offset);
}

int Setting(const wchar_t* key, int fallback, int low, int high)
{
    return std::clamp(static_cast<int>(GetPrivateProfileIntW(L"General", key, fallback, ini.c_str())), low, high);
}

void ReadOptions()
{
    constexpr float bad[]{0.5f, 1.0f, 2.0f};
    constexpr float shimmer[]{0.0f, 1.5f, 3.0f};
    options.weather = Setting(L"WeatherCycle", 1, 0, 1) != 0;
    options.lighting = Setting(L"BiomeLighting", 1, 0, 1) != 0;
    options.badWeather = bad[Setting(L"BadWeather", 1, 0, 2)];
    options.weatherMinutes = static_cast<float>(Setting(L"WeatherLength", 10, 2, 60));
    options.shimmer = shimmer[Setting(L"HeatShimmer", 1, 0, 2)];
    options.dayMinutes = Setting(L"DayLength", 30, 0, 120);
    options.nightMinutes = Setting(L"NightLength", 15, 0, 120);
    options.rates = RatesFor(options.dayMinutes, options.nightMinutes);
    options.customClock = options.dayMinutes > 0 || options.nightMinutes > 0;
    logFile.Enable(jc2::logging::Enabled(ini.c_str(), L"General"));
    options.cheats = cheats::Read(ini, [](const char* message) { logFile.Write(message); });
    char line[200];
    std::snprintf(line, sizeof(line), "Settings: weather cycle %s, bad weather x%.1f, weather length %.0f min, day %d "
        "min, night %d min, biome lighting %s, heat shimmer %.1f px.", options.weather ? "Varied" : "Vanilla",
        options.badWeather, options.weatherMinutes, options.dayMinutes, options.nightMinutes,
        options.lighting ? "Enabled" : "Vanilla", options.shimmer);
    logFile.Write(line);
}

struct State
{
    LARGE_INTEGER frequency{}, previous{};
    float elapsed{};
    // Weather cycle.
    Kind from{Kind::Clear}, to{Kind::Clear};
    float progress{1}, fade{90}, remaining{};
    bool started{};
    // Surroundings.
    Biomes biomes, target;
    float nextSurvey{}, cityShare{};
    float position[3]{};
    // Values written last frame, smoothed towards the current look.
    Look applied;
    float writtenCover{-1};
    bool overriding{};
    // Holds for scripted and other outside weather changes, in elapsed seconds.
    float holdUntil{};
    bool holding{};
    // Stock tables, taken from the game while it holds them and rewritten from these each frame.
    BYTE* environment{};
    float stockColors[ColorTables][kRows * 4]{}, writtenColors[ColorTables][kRows * 4]{};
    Fog stockFog[FogSets]{}, writtenFog[FogSets]{};
    bool tablesWritten{};
    // Weather the Set Weather cheat holds, or -1. snap skips the fade of the written values for one frame.
    int forced{-1};
    bool snap{};
    // Graphics Options atmosphere: the export, the values sent last, and recent rain for the haze.
    GraphicsOptionsSetAtmosphereFn setAtmosphere{};
    bool atmosphereResolved{}, atmosphereSent{};
    GraphicsOptionsAtmosphereV1 atmosphere{};
    float washed{};
    float nextReport{};
    std::mt19937 random{GetTickCount()};
} state;

float Roll()
{
    return std::uniform_real_distribution<float>(0.0f, 1.0f)(state.random);
}

float Hour()
{
    auto* clock = *At<BYTE**>(ClockVa);
    return clock ? Field<float>(clock, ClockHour) : 12.0f;
}

bool CameraPosition(float (&position)[3])
{
    const auto* cameras = *At<BYTE* const*>(CameraWorldVa);
    const auto* camera = cameras ? *reinterpret_cast<BYTE* const*>(cameras + Camera) : nullptr;
    if (!camera)
        return false;
    std::memcpy(position, camera + CameraTranslation, sizeof(position));
    return std::isfinite(position[0]) && std::isfinite(position[2]);
}

Biome ClimateAt(const BYTE* map, float x, float y, float z)
{
    const float point[3]{x, y, z};
    const auto band = (At<BYTE(__thiscall*)(const BYTE*, const float*)>(ClimateAtVa)(map, point) >> 3) & 7;
    switch (band)
    {
    case 1: return Biome::Snow;
    case 2: return Biome::Desert;
    case 3: return Biome::Jungle;
    default: return Biome::Temperate;
    }
}

/// Samples the climate at the camera and on a 600 m ring around it, and the distance to Panau City.
void Survey()
{
    const auto* map = *At<BYTE* const*>(ClimateMapVa);
    float p[3];
    if (!map || !CameraPosition(p))
        return;
    std::memcpy(state.position, p, sizeof(p));
    Biomes target;
    if (options.cheats.biome >= 0)
    {
        target.share[0] = 0;
        target.share[options.cheats.biome] = 1;
        state.target = target;
        state.cityShare = options.cheats.biome == static_cast<int>(Biome::City) ? 1.0f : 0.0f;
        return;
    }
    target.share[0] = 0;
    target.share[static_cast<int>(ClimateAt(map, p[0], p[1], p[2]))] += 2;
    for (int i = 0; i < 8; ++i)
    {
        const float angle = i * 0.785398f;
        target.share[static_cast<int>(ClimateAt(map, p[0] + 600 * std::cos(angle), p[1], p[2] + 600 * std::sin(angle)))]
            += 1;
    }
    float nearest = 1e9f;
    for (const auto& point : CityPoints)
        nearest = std::min(nearest, std::hypot(p[0] - point[0], p[2] - point[1]));
    // Full city within 1.5 km of a district centre, none beyond 3 km.
    const float city = std::clamp(1.0f - (nearest - 1500.0f) / 1500.0f, 0.0f, 1.0f);
    state.cityShare = city;
    for (auto& share : target.share)
        share = share / 10.0f * (1.0f - city);
    target.share[static_cast<int>(Biome::City)] += city;
    state.target = target;
}

void StartWeather(Kind next, float fade)
{
    char line[160];
    std::snprintf(line, sizeof(line), "Weather %s to %s over %.0f s in %s.", KindName(state.to), KindName(next), fade,
        BiomeName(state.biomes.Dominant()));
    logFile.Write(line);
    state.from = state.progress >= 1.0f ? state.to : state.from;
    state.to = next;
    state.progress = 0;
    state.fade = fade;
    state.remaining = options.weatherMinutes * 60.0f * (0.6f + 0.8f * Roll());
}

/// Advances the weather cycle by dt seconds.
void Cycle(float dt)
{
    if (!state.started)
    {
        state.started = true;
        state.to = PickKind(state.biomes.Dominant(), options.badWeather, Hour(), Kind::Count, Roll());
        state.from = state.to;
        state.progress = 1;
        state.remaining = options.weatherMinutes * 60.0f * (0.3f + 0.7f * Roll());
        char line[96];
        std::snprintf(line, sizeof(line), "Weather starts as %s in %s.", KindName(state.to),
            BiomeName(state.biomes.Dominant()));
        logFile.Write(line);
        return;
    }
    if (state.progress < 1.0f)
        state.progress = std::min(1.0f, state.progress + dt / state.fade);
    state.remaining -= dt;
    if (state.remaining <= 0)
        StartWeather(PickKind(state.biomes.Dominant(), options.badWeather, Hour(), state.to, Roll()),
            std::clamp(options.weatherMinutes * 12.0f, 45.0f, 180.0f));
}

/// Takes the stock colour tables and fog blocks when the game has loaded or replaced them.
void TakeStockTables(BYTE* environment, BYTE* weatherObject)
{
    auto* colors = environment + EnvironmentColors;
    auto* fog = weatherObject + WeatherFog;
    bool replaced = environment != state.environment || !state.tablesWritten;
    for (int t = 0; t < ColorTables && !replaced; ++t)
        replaced = std::memcmp(colors + t * ColorTableBytes, state.writtenColors[t], ColorTableBytes) != 0;
    replaced = replaced || std::memcmp(fog, state.writtenFog, sizeof(state.writtenFog)) != 0;
    if (!replaced)
        return;
    for (int t = 0; t < ColorTables; ++t)
        std::memcpy(state.stockColors[t], colors + t * ColorTableBytes, ColorTableBytes);
    std::memcpy(state.stockFog, fog, sizeof(state.stockFog));
    state.environment = environment;
    char line[200];
    const Fog& day = state.stockFog[Day];
    std::snprintf(line, sizeof(line), "Took the stock sky colours and fog. Day fog %.0f/%.0f/%.4f/%.0f/%.0f, noon "
        "sky %.3f %.3f %.3f.", day.start, day.end, day.density, day.height, day.range, state.stockColors[0][12 * 4],
        state.stockColors[0][12 * 4 + 1], state.stockColors[0][12 * 4 + 2]);
    logFile.Write(line);
}

void WriteTables(BYTE* environment, BYTE* weatherObject, const Look& look)
{
    auto* colors = environment + EnvironmentColors;
    for (int t = 0; t < ColorTables; ++t)
    {
        TintColors(state.stockColors[t], state.writtenColors[t], look);
        std::memcpy(colors + t * ColorTableBytes, state.writtenColors[t], ColorTableBytes);
    }
    ScaleFog(state.stockFog, state.writtenFog, look);
    std::memcpy(weatherObject + WeatherFog, state.writtenFog, sizeof(state.writtenFog));
    auto* light = &Field<float>(environment, EnvironmentLight);
    light[0] = light[1] = light[2] = look.light;
    state.tablesWritten = true;
}

void Approach(float& value, float target, float step)
{
    value += (target - value) * step;
}

void Report(const Look& look, float hour)
{
    char line[512];
    const auto& s = state.biomes.share;
    std::snprintf(line, sizeof(line), "%02d:%02d, %.4f h/s. At %.0f %.0f %.0f: %s (temperate %.2f, jungle %.2f, desert "
        "%.2f, snow %.2f, city %.2f). Weather %s to %s %.0f%%, next in %.0f s%s. Cover %.2f, rain %.2f, snow %.2f, "
        "gloom %.2f, fog x%.2f, distance x%.2f, light %.2f.",
        static_cast<int>(hour), static_cast<int>(std::fmod(hour, 1.0f) * 60.0f),
        BandRate(options.customClock ? options.rates : ClockRates{}, hour), state.position[0], state.position[1],
        state.position[2], BiomeName(state.biomes.Dominant()), s[0], s[1], s[2], s[3], s[4], KindName(state.from),
        KindName(state.to), state.progress * 100.0f, state.remaining, state.holding ? ", held by a script" : "",
        look.cover, look.rain, look.snow, look.gloom, look.fogDensity, look.fogDistance, look.light);
    logFile.Write(line);
    if (!state.setAtmosphere)
        return;
    const auto& sent = state.atmosphere;
    if (state.atmosphereSent)
        std::snprintf(line, sizeof(line), "Graphics Options atmosphere: fog x%.2f, fog colour %.2f %.2f %.2f at %.0f%%, "
            "clouds %.2f, haze x%.2f.", sent.fogDensity, sent.fogColor[0], sent.fogColor[1], sent.fogColor[2],
            sent.fogColorWeight * 100.0f, sent.cloudCoverage, sent.haze);
    else
        std::snprintf(line, sizeof(line), "Graphics Options atmosphere: stock.");
    logFile.Write(line);
}

/// <summary>Finds the Graphics Options export once, on the first frame, after every mod has loaded.</summary>
void ResolveAtmosphere()
{
    state.atmosphereResolved = true;
    const auto module = GetModuleHandleW(L"JC2GraphicsOptions.asi");
    state.setAtmosphere = module ? reinterpret_cast<GraphicsOptionsSetAtmosphereFn>(GetProcAddress(module,
        GRAPHICS_OPTIONS_SET_ATMOSPHERE)) : nullptr;
    logFile.Write(state.setAtmosphere ? "Found Graphics Options. Its height fog, volumetric clouds and sky haze follow "
        "the weather." : "Graphics Options 0.10.0 or later is not loaded. Its atmosphere is left alone.");
}

/// <summary>Sends the atmosphere to Graphics Options when it changed, or restores stock when both the weather cycle
/// and biome lighting are Vanilla.</summary>
void SendAtmosphere(const Look& look, bool weatherDriven, float heat)
{
    if (!state.setAtmosphere)
        return;
    if (!weatherDriven && !options.lighting)
    {
        if (state.atmosphereSent)
            state.setAtmosphere(nullptr);
        state.atmosphereSent = false;
        return;
    }
    const auto next = AtmosphereFor(look, weatherDriven, heat, state.washed);
    if (state.atmosphereSent && std::memcmp(&next, &state.atmosphere, sizeof(next)) == 0)
        return;
    state.atmosphere = next;
    state.atmosphereSent = state.setAtmosphere(&next) != 0;
}

/// Runs once per frame before the game updates its environment.
void Update(BYTE* environment)
{
    if (liveSettings.Changed())
        ReadOptions();
    if (!state.atmosphereResolved)
        ResolveAtmosphere();
    LARGE_INTEGER now{};
    QueryPerformanceCounter(&now);
    if (!state.frequency.QuadPart)
        QueryPerformanceFrequency(&state.frequency);
    const float dt = state.previous.QuadPart ? std::min(0.25f, static_cast<float>(now.QuadPart -
        state.previous.QuadPart) / static_cast<float>(state.frequency.QuadPart)) : 0.0f;
    state.previous = now;
    state.elapsed += dt;
    auto* weatherObject = Field<BYTE*>(environment, EnvironmentWeather);
    auto* precipitation = weatherObject ? Field<BYTE*>(weatherObject, WeatherPrecipitation) : nullptr;
    if (!weatherObject || !precipitation)
        return;

    if (state.elapsed >= state.nextSurvey)
    {
        state.nextSurvey = state.elapsed + 0.5f;
        Survey();
    }
    // Biomes blend over about 10 s, so flying across a border fades the lighting.
    state.biomes = Approach(state.biomes, state.target, dt, 0.1f);

    // A script or save load that sets the cover holds the cycle until it has been quiet for a while.
    auto& cover = Field<float>(weatherObject, WeatherCover);
    const bool transition = Field<BYTE>(weatherObject, WeatherTransition) != 0;
    if (transition || (state.overriding && std::fabs(cover - state.writtenCover) > 1e-4f))
        state.holdUntil = std::max(state.holdUntil, state.elapsed + ExternalHold);
    const bool hold = state.elapsed < state.holdUntil;
    if (hold != state.holding)
    {
        state.holding = hold;
        char line[96];
        std::snprintf(line, sizeof(line), hold ? "Cloud cover set to %.2f by the game. Holding the weather cycle." :
            "Weather cycle resumes from cloud cover %.2f.", cover);
        logFile.Write(line);
        if (!hold)
            state.applied.cover = cover;
    }

    // Set Weather holds a weather until Cycle is chosen, over scripted holds too. Cycle then picks the next weather.
    if (options.cheats.weather != state.forced)
    {
        state.forced = options.cheats.weather;
        if (state.forced >= 0)
        {
            state.from = state.to = static_cast<Kind>(state.forced);
            state.progress = 1;
            state.started = true;
            state.snap = true;
        }
        else
            state.remaining = 0;
    }
    const bool forced = state.forced >= 0;
    if (options.weather && !forced)
        Cycle(dt);
    const bool driveWeather = forced || (options.weather && !hold);
    const Look look = Combine(state.biomes, state.from, state.to, state.progress, driveWeather, options.lighting);
    // Written values follow the look with a 6 s time constant so holds, loads and setting changes fade.
    const float step = state.snap ? 1.0f : 1.0f - std::exp(-dt / 6.0f);
    state.snap = false;
    auto& a = state.applied;
    if (!state.overriding && !hold && !forced)
        a.cover = cover;
    Approach(a.cover, look.cover, step);
    Approach(a.rain, look.rain, step);
    Approach(a.snow, look.snow, step);
    Approach(a.gloom, look.gloom, step);
    Approach(a.fogDensity, look.fogDensity, step);
    Approach(a.fogDistance, look.fogDistance, step);
    Approach(a.light, look.light, step);
    a.tint = weather::Lerp(a.tint, look.tint, step);
    Approach(a.whiten, look.whiten, step);
    Approach(a.snowSky, look.snowSky, step);
    Approach(a.air.clouds, look.air.clouds, step);
    Approach(a.air.haze, look.air.haze, step);
    Approach(a.air.fogWeight, look.air.fogWeight, step);
    a.air.fog = weather::Lerp(a.air.fog, look.air.fog, step);
    // Rain washes the haze out, recovering over about 10 minutes.
    state.washed = std::max(std::clamp(a.rain, 0.0f, 1.0f), state.washed * std::exp(-dt / 600.0f));

    if (driveWeather)
    {
        cover = a.cover;
        state.writtenCover = a.cover;
        Field<BYTE>(precipitation, PrecipitationOverride) = 1;
        Field<float>(precipitation, PrecipitationIntensity) = a.rain;
        Field<float>(precipitation, PrecipitationStorm) = std::max(0.0f, a.rain * 1.5f - 1.0f);
        Field<float>(precipitation, PrecipitationSnow) = a.snow;
        state.overriding = true;
    }
    else if (state.overriding)
    {
        Field<BYTE>(precipitation, PrecipitationOverride) = 0;
        state.overriding = false;
    }

    TakeStockTables(environment, weatherObject);
    WriteTables(environment, weatherObject, a);

    const float hour = Hour();
    // Heat shimmer: desert share, through the hottest hours, fading with cloud and rain.
    const float heat = std::clamp((hour - 9.0f) / 2.0f, 0.0f, 1.0f) * std::clamp((18.0f - hour) / 2.0f, 0.0f, 1.0f);
    shimmer::SetStrength(options.shimmer * state.biomes.share[static_cast<int>(Biome::Desert)] * heat *
        (1.0f - std::clamp(a.gloom * 1.5f, 0.0f, 1.0f)) * (1.0f - std::clamp(a.rain * 2.0f, 0.0f, 1.0f)));
    SendAtmosphere(a, driveWeather, heat);

    if (logFile.Enabled() && state.elapsed >= state.nextReport)
    {
        state.nextReport = state.elapsed + 10.0f;
        Report(a, hour);
    }
}

bool SafeUpdate(BYTE* environment)
{
    __try
    {
        Update(environment);
        return true;
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
        return false;
    }
}

/// Callee each hook forwards to: the stock function, or another mod's hook found at the site.
DWORD nextClockTick{}, nextEnvironmentUpdate{};
void* nextDayCycle{};

void __fastcall EnvironmentUpdate(BYTE* environment, void*, DWORD flag)
{
    {
        const jc2::HandlerScope handler("PanauWeather::Environment");
        static bool reported{};
        if (environment && !SafeUpdate(environment) && !reported)
        {
            reported = true;
            logFile.Write("The weather update faulted. Skipped this frame.");
        }
    }
    reinterpret_cast<void(__thiscall*)(BYTE*, DWORD)>(nextEnvironmentUpdate)(environment, flag);
}

/// Scales the time step by the custom clock rate for the current hour band and the time cheats.
void __fastcall ClockTick(BYTE* clock, void*)
{
    const auto tick = reinterpret_cast<void(__thiscall*)(BYTE*)>(nextClockTick);
    const float setHour = cheats::TakeHour();
    if (setHour >= 0)
        Field<float>(clock, ClockHour) = setHour;
    const auto& c = options.cheats;
    if (!options.customClock && !c.freeze && c.speed == 1)
        return tick(clock);
    auto& scale = Field<float>(clock, ClockScale);
    const float hour = Field<float>(clock, ClockHour);
    const float stock = scale;
    const float rate = options.customClock ? BandRate(options.rates, hour) / BandRate(ClockRates{}, hour) : 1.0f;
    scale = c.freeze ? 0.0f : stock * rate * c.speed;
    tick(clock);
    scale = stock;
}

/// Holds the weather cycle for 10 minutes when a mission or cutscene sets the cloud cover.
DWORD __fastcall DayCycle(BYTE* self, void*, DWORD event, DWORD argument)
{
    const auto* world = *At<BYTE* const*>(GameWorldVa);
    const auto* environment = world ? *reinterpret_cast<BYTE* const*>(world + Environment) : nullptr;
    const auto* weatherObject = environment ? *reinterpret_cast<BYTE* const*>(environment + EnvironmentWeather) :
        nullptr;
    const float before = weatherObject ? *reinterpret_cast<const float*>(weatherObject + WeatherCover) : 0.0f;
    const auto result = reinterpret_cast<DWORD(__thiscall*)(BYTE*, DWORD, DWORD)>(nextDayCycle)(self, event, argument);
    // World-data events that fire while the world loads, before the first weather update, do not hold.
    if (state.started && weatherObject && (*reinterpret_cast<const float*>(weatherObject + WeatherCover) != before ||
        weatherObject[WeatherTransition]))
    {
        state.holdUntil = std::max(state.holdUntil, state.elapsed + ScriptedHold);
        logFile.Write("A mission or cutscene set the weather. Holding the weather cycle for 10 minutes.");
    }
    return result;
}

enum Site { ClockSite, EnvironmentSiteIndex, SiteCount };
constexpr DWORD stockTarget[SiteCount]{ClockTickVa, EnvironmentUpdateVa};
DWORD* const nextTarget[SiteCount]{&nextClockTick, &nextEnvironmentUpdate};

jc2::Patch patches[]{
    {ClockTickSite, reinterpret_cast<void*>(&ClockTick), 0xE8, {}, 5},
    {EnvironmentSite, reinterpret_cast<void*>(&EnvironmentUpdate), 0xE8, {}, 5},
};

/// Points each hook at the callee its site calls now, so a hook another mod placed first keeps running.
void ChainSites()
{
    for (int site = 0; site < SiteCount; ++site)
    {
        auto& patch = patches[site];
        const BYTE* bytes = At<const BYTE*>(patch.va);
        std::memcpy(patch.expected.data(), bytes, patch.size);
        DWORD target = stockTarget[site];
        if (bytes[0] == 0xE8)
        {
            DWORD displacement{};
            std::memcpy(&displacement, bytes + 1, sizeof(displacement));
            target = patch.va + 5 + displacement;
        }
        if (target != stockTarget[site])
        {
            char line[160];
            std::snprintf(line, sizeof(line), "Call site 0x%06lX already calls 0x%08lX instead of 0x%06lX. Chained to it.",
                patch.va, target, stockTarget[site]);
            logFile.Write(line);
        }
        *nextTarget[site] = reinterpret_cast<DWORD>(At<BYTE*>(target));
    }
}

bool Install()
{
    ReadOptions();
    ChainSites();
    jc2::HookTiming timing;
    const bool hooked = jc2::WriteGameplayPatches(game, patches, true, timing);
    logFile.Write(hooked ? "Hooked the clock tick and the environment update." :
        "Could not write the clock and environment call sites. Weather stays stock.");
    auto** slot = At<void**>(DayCycleSlotVa);
    nextDayCycle = *slot;
    if (nextDayCycle != At<void*>(DayCycleVa))
        logFile.Write("The day cycle event handler is already replaced. Chained to it.");
    logFile.Write(jc2::ReplaceCallback(slot, nextDayCycle, reinterpret_cast<void*>(&DayCycle)) ?
        "Hooked the day cycle event." : "Could not hook the day cycle event. Scripted weather holds for 20 s only.");
    logFile.Write(shimmer::Install(game, [](const char* message) { logFile.Write(message); }) ?
        "Registered the heat shimmer pass." : "Could not register the heat shimmer pass. Check Asset Composition "
        "0.16.0 or later.");
    return hooked;
}
}

extern "C" __declspec(dllexport) void __cdecl InitializeASI()
{
    static LONG initialized{};
    if (InterlockedExchange(&initialized, 1))
        return;
    wchar_t exe[MAX_PATH];
    const DWORD length = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!length || length >= MAX_PATH)
        return;
    const auto root = std::filesystem::path(exe).parent_path();
    ini = jc2::SettingsFile(root, "jc2.panau-weather");
    game = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    logFile.Begin((root / L"JC2PanauWeather.log").c_str(), jc2::logging::Enabled(ini.c_str(), L"General"));
    logFile.Write("Panau Weather " MOD_VERSION " loaded.");
    jc2::QueueStartup("PanauWeather::Install", [] { return Install(); }, logFile.Enabled() ? logFile.Path() : nullptr);
}
