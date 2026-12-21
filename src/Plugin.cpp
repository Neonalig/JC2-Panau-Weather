#include <Windows.h>
#include "Atmosphere.h"
#include "Cheats.h"
#include "JC2Callbacks.h"
#include "JC2Display.h"
#include "JC2GameplayPatches.h"
#include "JC2Handlers.h"
#include "JC2Logging.h"
#include "JC2Settings.h"
#include "JC2Startup.h"
#include "Lighting.h"
#include "JC2Window.h"
#include "Manifest.h"
#include "Particles.h"
#include "Shimmer.h"
#include "Tour.h"
#include "Weather.h"
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <vector>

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
// Precipitation (0xA49AA0): 1,000 particles kept in a box of half size +0x44 (3 m) around the camera, intensity at
// +0x48, storm at +0x4C, snow share at +0x50. The update (0xA444D0) draws intensity x 1,000 of them, each one snow
// with the odds of the snow share. The weather update keeps intensity, storm and snow share when the byte at +0x5D
// is set. Rain sound follows intensity x (1 - snow share) (0xA40080).
constexpr DWORD WeatherFog = 0xE4, WeatherPrecipitation = 0x204, WeatherLight = 0x83C, WeatherCover = 0x85C,
    WeatherTransition = 0x876;
constexpr DWORD PrecipitationBox = 0x44, PrecipitationIntensity = 0x48, PrecipitationStorm = 0x4C;
constexpr DWORD PrecipitationSnow = 0x50, PrecipitationOverride = 0x5D;
// Particle store: camera position at +4 from the last update, capacity at +0x40, live count at +0x54, particles at
// +0x58. The spawner (0xA3FE40) appends at most 10 a frame at the end. +0x5C is set while a 100 m ray up from the
// camera hits cover (0xA54160): then nothing spawns and particles leaving the box are dropped.
constexpr DWORD PrecipitationCamera = 0x4, PrecipitationCapacity = 0x40, PrecipitationCount = 0x54;
constexpr DWORD PrecipitationParticles = 0x58, PrecipitationSheltered = 0x5C;
constexpr float StockBox = 3.0f;
// The particle step (0xA7C460) scales the frame time by four constants: rain drifts sideways at 3 and falls at 15
// m/s, snow drifts at 4 x 0.15 and falls at 1 m/s. These are the addresses of those mulss operands.
constexpr DWORD RainSideOperand = 0xA7C488, SnowFallOperand = 0xA7C49E, RainFallOperand = 0xA7C4A6;
constexpr DWORD SnowSideOperand = 0xA7C4C3;
// The weather update (0xA54011) colours rain and snow by the scene light times three constants and stores the result
// in the precipitation render block. These are the addresses of the red, green and blue mulss operands.
constexpr DWORD DropRedOperand = 0xA54039, DropGreenOperand = 0xA5402E, DropBlueOperand = 0xA54049;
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
std::filesystem::path ini, gameRoot;

/// Particle speeds the precipitation step reads, in its own units. Stock until a weather is driven.
struct DropSpeeds
{
    float rainSide{3}, rainFall{-15}, snowSide{0.15f}, snowFall{-1};
    weather::Color color{weather::kStockDrops};
} drops;
bool dusty{};

struct Options
{
    bool weather{true}, lighting{true};
    float badWeather{1}, weatherMinutes{10}, transition{60}, shimmer{1.5f};
    int dayMinutes{30}, nightMinutes{15};
    ClockRates rates;
    bool customClock{true};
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
    options.transition = static_cast<float>(Setting(L"WeatherTransition", 60, 0, INT_MAX));
    options.shimmer = shimmer[Setting(L"HeatShimmer", 1, 0, 2)];
    options.dayMinutes = Setting(L"DayLength", 30, 0, 120);
    options.nightMinutes = Setting(L"NightLength", 15, 0, 120);
    options.rates = RatesFor(options.dayMinutes, options.nightMinutes);
    options.customClock = options.dayMinutes > 0 || options.nightMinutes > 0;
    logFile.Enable(jc2::logging::Enabled(ini.c_str(), L"General"));
    char line[200];
    std::snprintf(line, sizeof(line), "Settings: weather cycle %s, bad weather x%.1f, weather length %.0f min, "
        "transition %.0f s, day %d min, night %d min, biome lighting %s, heat shimmer %.1f px.",
        options.weather ? "Varied" : "Vanilla", options.badWeather, options.weatherMinutes, options.transition,
        options.dayMinutes, options.nightMinutes,
        options.lighting ? "Enabled" : "Vanilla", options.shimmer);
    logFile.Write(line);
}

/// What the written look is heading for. A change to any of these begins a weather transition.
/// drive is false while the stock cycle or a scripted hold owns the weather. exact holds the weather type in every
/// biome, for Set Weather and the Test Tour.
struct WeatherTarget
{
    Kind to{Kind::Clear};
    bool drive{}, exact{}, lighting{};

    bool operator!=(const WeatherTarget& other) const
    {
        return to != other.to || drive != other.drive || exact != other.exact || lighting != other.lighting;
    }
};

struct State
{
    LARGE_INTEGER frequency{}, previous{};
    float elapsed{};
    // Weather cycle. from is the weather before the current change.
    Kind from{Kind::Clear}, to{Kind::Clear};
    float remaining{};
    bool started{};
    // What the written look is heading for, and the fade towards it. snap makes the next change instant.
    WeatherTarget target{};
    Transition transition;
    bool snap{true};
    // Surroundings.
    Biomes biomes, biomeTarget;
    float nextSurvey{}, cityShare{};
    float position[3]{};
    // Values written last frame.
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
    // Weather the Set Weather cheat or the Test Tour holds, -1 for the cycle, -2 to choose again.
    int forced{-1};
    // Graphics Options atmosphere: the export, the values sent last, and recent rain for the haze.
    GraphicsOptionsSetAtmosphereFn setAtmosphere{};
    bool atmosphereResolved{}, atmosphereSent{};
    GraphicsOptionsAtmosphereV4 atmosphere{};
    // True when the next atmosphere sent should show at once: a Test Tour step or restore, Set Weather or Set Time,
    // the first weather after a load, or Weather Transition Instant.
    bool instantAtmosphere{};
    // Direction the wind blows towards, in radians from world x, drifting slowly.
    float windAngle{};
    float washed{};
    float nextReport{};
    std::mt19937 random{GetTickCount()};
    // Precipitation particles: the count last frame, particles spread since the last report, and when the spawn
    // reports end.
    unsigned particles{};
    unsigned spread{};
    float particleLogUntil{}, nextParticleLog{};
} state;

/// Test Tour progress. result is written by the capture callback on a worker thread.
struct TourRun
{
    std::vector<tour::Step> steps;
    size_t step{};
    float stepStart{}, captureStart{};
    bool active{}, capturing{}, snapBiomes{};
    int saved{}, failed{};
    std::filesystem::path folder;
    std::FILE* table{};
    // Scene and output capture results, -1 while pending. hdr is true when the output capture also writes HDR.
    std::atomic<int> result{-1}, outputResult{-1};
    bool hdr{};
    // Hour, weather cycle, weather change and surroundings when the tour started, restored when it ends.
    float hour{};
    Kind from{}, to{};
    float remaining{}, cityShare{};
    WeatherTarget target{};
    Transition transition;
    Biomes biomes;
} run;

const tour::Step* TourStep()
{
    return run.active ? &run.steps[run.step] : nullptr;
}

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
    const int forcedBiome = TourStep() ? static_cast<int>(TourStep()->biome) : cheats::Current().biome;
    if (forcedBiome >= 0)
    {
        target.share[0] = 0;
        target.share[forcedBiome] = 1;
        state.biomeTarget = target;
        state.cityShare = forcedBiome == static_cast<int>(Biome::City) ? 1.0f : 0.0f;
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
    state.biomeTarget = target;
}

void StartWeather(Kind next)
{
    state.to = next;
    state.remaining = options.weatherMinutes * 60.0f * (0.6f + 0.8f * Roll());
}

/// Starts fading the written look towards a new target. The Test Tour and its restore switch at once.
void BeginTransition(const WeatherTarget& target)
{
    if (!(target != state.target))
        return;
    const WeatherTarget previous = state.target;
    state.target = target;
    const float seconds = TransitionSeconds(options.transition, run.active || state.snap);
    state.snap = false;
    state.transition.Begin(state.applied, seconds);
    state.instantAtmosphere = state.instantAtmosphere || seconds <= 0;
    if (target.to != previous.to)
        state.from = previous.to;
    const char* cause = run.active ? "Test Tour" : target.drive != previous.drive ? (target.drive ? "weather cycle resumes" :
        "game weather") : target.exact != previous.exact || (target.exact && target.to != previous.to) ?
        "Set Weather" : target.lighting != previous.lighting ? "biome lighting" : "cycle";
    char line[200];
    std::snprintf(line, sizeof(line), "Weather %s to %s over %.0f s in %s, %s.", KindName(previous.to),
        KindName(target.to), seconds, BiomeName(state.biomes.Dominant()), cause);
    logFile.Write(line);
}

/// Advances the weather cycle by dt seconds.
void Cycle(float dt)
{
    if (!state.started)
    {
        state.started = true;
        state.to = PickKind(state.biomes.Dominant(), options.badWeather, Hour(), Kind::Count, Roll());
        state.snap = true;
        state.remaining = options.weatherMinutes * 60.0f * (0.3f + 0.7f * Roll());
        char line[96];
        std::snprintf(line, sizeof(line), "Weather starts as %s in %s.", KindName(state.to),
            BiomeName(state.biomes.Dominant()));
        logFile.Write(line);
        return;
    }
    state.remaining -= dt;
    if (state.remaining <= 0)
        StartWeather(PickKind(state.biomes.Dominant(), options.badWeather, Hour(), state.to, Roll()));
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
    char line[512];
    const Fog& day = state.stockFog[Day];
    std::snprintf(line, sizeof(line), "Took the stock sky colours and fog. Day fog start/end/density/height/range "
        "%.0f/%.0f/%.4f/%.0f/%.0f, rain %.0f/%.0f/%.4f/%.0f/%.0f, snow %.0f/%.0f/%.4f/%.0f/%.0f.", day.start, day.end,
        day.density, day.height, day.range, state.stockFog[RainDay].start, state.stockFog[RainDay].end,
        state.stockFog[RainDay].density, state.stockFog[RainDay].height, state.stockFog[RainDay].range,
        state.stockFog[SnowDay].start, state.stockFog[SnowDay].end, state.stockFog[SnowDay].density,
        state.stockFog[SnowDay].height, state.stockFog[SnowDay].range);
    logFile.Write(line);
    for (int t = 0; t < ColorTables; ++t)
    {
        const float* c = state.stockColors[t];
        constexpr int noon = 12 * 4, rain = (kHours + 12) * 4, snow = (2 * kHours + 12) * 4;
        std::snprintf(line, sizeof(line), "Stock colour table %d at noon: clear %.3f %.3f %.3f, rain %.3f %.3f %.3f, "
            "snow %.3f %.3f %.3f.", t, c[noon], c[noon + 1], c[noon + 2], c[rain], c[rain + 1], c[rain + 2], c[snow],
            c[snow + 1], c[snow + 2]);
        logFile.Write(line);
    }
    const float* sky = state.stockColors[0];
    std::snprintf(line, sizeof(line), "Stock colour table 0 clear sky at 08:00 %.3f %.3f %.3f, 19:00 %.3f %.3f %.3f, "
        "00:00 %.3f %.3f %.3f.", sky[8 * 4], sky[8 * 4 + 1], sky[8 * 4 + 2], sky[19 * 4], sky[19 * 4 + 1],
        sky[19 * 4 + 2], sky[0], sky[1], sky[2]);
    logFile.Write(line);
}

void WriteTables(BYTE* environment, BYTE* weatherObject, const Look& look)
{
    float camera[3];
    const float height = CameraPosition(camera) ? camera[1] : state.position[1];
    auto* colors = environment + EnvironmentColors;
    for (int t = 0; t < ColorTables; ++t)
    {
        TintColors(state.stockColors[t], state.writtenColors[t], look);
        std::memcpy(colors + t * ColorTableBytes, state.writtenColors[t], ColorTableBytes);
    }
    ScaleFog(state.stockFog, state.writtenFog, look, height);
    std::memcpy(weatherObject + WeatherFog, state.writtenFog, sizeof(state.writtenFog));
    auto* light = &Field<float>(environment, EnvironmentLight);
    light[0] = light[1] = light[2] = look.light;
    state.tablesWritten = true;
}

void Report(const Look& look, float hour)
{
    char line[768];
    const auto& s = state.biomes.share;
    std::snprintf(line, sizeof(line), "%02d:%02d, %.4f h/s. At %.0f %.0f %.0f: %s (temperate %.2f, jungle %.2f, desert "
        "%.2f, snow %.2f, city %.2f). Weather %s to %s %.0f%%, next in %.0f s%s. Cover %.2f, rain %.2f, snow %.2f, "
        "gloom %.2f, fog x%.2f, distance x%.2f, light %.2f, ground fog %.2f, drop box %.1f m, wind %.1f m/s, fall "
        "x%.2f. Day fog written end %.0f, density %.4f, height %.0f, range %.0f.",
        static_cast<int>(hour), static_cast<int>(std::fmod(hour, 1.0f) * 60.0f),
        BandRate(options.customClock ? options.rates : ClockRates{}, hour), state.position[0], state.position[1],
        state.position[2], BiomeName(state.biomes.Dominant()), s[0], s[1], s[2], s[3], s[4], KindName(state.from),
        KindName(state.to), state.transition.progress * 100.0f, state.remaining, state.holding ? ", held by a script" : "",
        look.cover, look.rain, look.snow, look.gloom, look.fogDensity, look.fogDistance, look.light, look.ground,
        look.box, look.wind, look.fall, state.writtenFog[Day].end, state.writtenFog[Day].density,
        state.writtenFog[Day].height, state.writtenFog[Day].range);
    logFile.Write(line);
    if (!state.setAtmosphere)
        return;
    const auto& sent = state.atmosphere;
    if (state.atmosphereSent)
        std::snprintf(line, sizeof(line), "Graphics Options atmosphere: fog x%.2f, fog colour %.2f %.2f %.2f at %.0f%%, "
            "clouds %.2f, haze x%.2f, fog height x%.2f, precipitation %.2f (snow %.2f, dust %.2f), wind %.1f m/s "
            "towards %.2f %.2f.", sent.fogDensity, sent.fogColor[0], sent.fogColor[1], sent.fogColor[2],
            sent.fogColorWeight * 100.0f, sent.cloudCoverage, sent.haze, sent.fogHeight, sent.precipitation,
            sent.snowShare, sent.dustShare, sent.windSpeed, sent.windDirection[0], sent.windDirection[1]);
    else
        std::snprintf(line, sizeof(line), "Graphics Options atmosphere: stock.");
    logFile.Write(line);
}

/// <summary>Finds the Graphics Options export once, on the first frame, after every mod has loaded.</summary>
void ResolveAtmosphere()
{
    state.atmosphereResolved = true;
    state.windAngle = Roll() * 6.2831853f;
    const auto module = GetModuleHandleW(L"GraphicsOptions.asi");
    state.setAtmosphere = module ? reinterpret_cast<GraphicsOptionsSetAtmosphereFn>(GetProcAddress(module,
        GRAPHICS_OPTIONS_SET_ATMOSPHERE)) : nullptr;
    logFile.Write(state.setAtmosphere ? "Found Graphics Options. Its height fog, volumetric clouds, sky haze, "
        "precipitation and sea follow the weather." : "Graphics Options is not loaded. Its atmosphere is left alone.");
}

/// <summary>Sends the atmosphere to Graphics Options when it changed, or restores stock when both the weather cycle
/// and biome lighting are Vanilla.</summary>
void SendAtmosphere(const Look& look, bool weatherDriven, float heat, float hour)
{
    if (!state.setAtmosphere)
        return;
    const bool instant = state.instantAtmosphere;
    state.instantAtmosphere = false;
    if (!weatherDriven && !options.lighting)
    {
        if (state.atmosphereSent)
            state.setAtmosphere(nullptr);
        state.atmosphereSent = false;
        return;
    }
    // The wind swings up to about 30 degrees either way over an hour and a half.
    const float angle = state.windAngle + 0.5f * std::sin(state.elapsed / 900.0f);
    const auto next = AtmosphereFor(look, weatherDriven, heat, state.washed, std::cos(angle), std::sin(angle),
        instant, hour);
    if (state.atmosphereSent && std::memcmp(&next, &state.atmosphere, sizeof(next)) == 0)
        return;
    state.atmosphere = next;
    state.atmosphereSent = state.setAtmosphere(reinterpret_cast<const GraphicsOptionsAtmosphereV1*>(&next)) != 0;
    static bool refused{}, reportedInstant{};
    if (!state.atmosphereSent && !refused)
    {
        refused = true;
        logFile.Write("Graphics Options refused the atmosphere. Graphics Options 0.12.3 or later is needed.");
    }
    if (state.atmosphereSent && instant && !reportedInstant)
    {
        reportedInstant = true;
        logFile.Write("Sent the Graphics Options atmosphere to show at once, for a Test Tour step, a cheat, a load "
            "or Weather Transition Instant.");
    }
}

/// Stores a capture result in the std::atomic<int> passed as context: 1 saved, 0 failed.
void __cdecl TourShotDone(bool saved, void* context)
{
    *static_cast<std::atomic<int>*>(context) = saved ? 1 : 0;
}

/// Sets the clock, weather and biome of the current tour step. They snap on the next update.
void BeginTourStep()
{
    const auto& step = run.steps[run.step];
    cheats::RequestHour(static_cast<float>(step.hour));
    run.stepStart = state.elapsed;
    run.capturing = false;
    run.result = -1;
    run.snapBiomes = true;
    state.nextSurvey = 0;
    state.forced = -2;
    char line[160];
    std::snprintf(line, sizeof(line), "Tour %zu/%zu: %s, %s, %02d:00", run.step + 1, run.steps.size(),
        KindName(step.kind), BiomeName(step.biome), step.hour);
    jc2::ShowToast(line, jc2::HudStatusIcon::Info);
    logFile.Write(line);
    std::snprintf(line, sizeof(line), "Step %zu/%zu: %s, %s, %02d:00", run.step + 1, run.steps.size(),
        KindName(step.kind), BiomeName(step.biome), step.hour);
    cheats::ShowTour(line);
}

void EndTour(const char* reason)
{
    if (!run.active)
        return;
    run.active = false;
    run.capturing = false;
    cheats::ShowTour(nullptr);
    cheats::RequestHour(run.hour);
    // The weather change in progress when the tour started carries on. Anything else switches at once.
    state.from = run.from;
    state.to = run.to;
    state.remaining = run.remaining;
    state.target = run.target;
    state.transition = run.transition;
    state.snap = true;
    state.instantAtmosphere = true;
    state.biomes = state.biomeTarget = run.biomes;
    state.cityShare = run.cityShare;
    state.nextSurvey = 0;
    // A Set Weather choice comes back on the next update; the cycle resumes where it was.
    state.forced = cheats::Current().weather >= 0 ? -2 : -1;
    if (run.table)
        std::fclose(run.table);
    run.table = nullptr;
    char line[512];
    std::snprintf(line, sizeof(line), "Test Tour %s after %zu of %zu steps: %d shots saved, %d failed, in %s.", reason,
        run.step, run.steps.size(), run.saved, run.failed, run.folder.string().c_str());
    logFile.Write(line);
    std::snprintf(line, sizeof(line), "Test Tour restored %05.2f h, %s towards %s at %.0f%%, %s surroundings.", run.hour,
        KindName(run.from), KindName(run.to), run.transition.progress * 100.0f, BiomeName(run.biomes.Dominant()));
    logFile.Write(line);
    const auto relative = (std::filesystem::path(L"AssetComposition") / L"Captures" / run.folder.filename()).string();
    std::snprintf(line, sizeof(line), "Tour %s: %d Shots in %s", reason, run.saved, relative.c_str());
    jc2::ShowToast(line, run.failed || run.step < run.steps.size() ? jc2::HudStatusIcon::Warning :
        jc2::HudStatusIcon::Success);
}

std::string Utf8(const std::wstring& text)
{
    if (text.empty())
        return {};
    const int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr,
        nullptr);
    std::string out(static_cast<size_t>(size), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), size, nullptr, nullptr);
    return out;
}

/// Returns the file version of the game executable, such as 1.0.0.2.
std::string GameVersion()
{
    wchar_t exe[MAX_PATH]{};
    GetModuleFileNameW(nullptr, exe, MAX_PATH);
    DWORD handle{};
    const DWORD size = GetFileVersionInfoSizeW(exe, &handle);
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info{};
    UINT length{};
    if (!size || !GetFileVersionInfoW(exe, 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || !info)
        return "unknown";
    char text[48];
    std::snprintf(text, sizeof(text), "%lu.%lu.%lu.%lu", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
        HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return text;
}

/// Returns every key of a settings file as JSON members named "Section/Key".
std::string SettingsJson(const std::filesystem::path& file)
{
    std::string out;
    std::vector<wchar_t> sections(4096), keys(16384);
    const DWORD sectionLength = GetPrivateProfileSectionNamesW(sections.data(), static_cast<DWORD>(sections.size()),
        file.c_str());
    for (const wchar_t* section = sections.data(); section < sections.data() + sectionLength && *section;
         section += wcslen(section) + 1)
    {
        const DWORD keyLength = GetPrivateProfileSectionW(section, keys.data(), static_cast<DWORD>(keys.size()),
            file.c_str());
        for (const wchar_t* pair = keys.data(); pair < keys.data() + keyLength && *pair; pair += wcslen(pair) + 1)
        {
            const std::wstring entry = pair;
            const auto equals = entry.find(L'=');
            if (equals == std::wstring::npos)
                continue;
            out += (out.empty() ? "" : ", ") + tour::JsonString(Utf8(section) + "/" + Utf8(entry.substr(0, equals))) +
                ": " + tour::JsonString(Utf8(entry.substr(equals + 1)));
        }
    }
    return "{" + out + "}";
}

/// Writes tour.json: the game and mod versions and the settings of Panau Weather, Graphics Options and Asset
/// Composition, so captures can be compared across builds.
void WriteTourManifest(tour::Mode mode, const std::tm& started)
{
    char when[32];
    std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &started);
    std::string mods;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(gameRoot / L"AssetComposition" / L"mods", error))
    {
        const auto name = entry.path().filename().wstring();
        constexpr std::wstring_view suffix = L".jc2settings.json";
        if (name.size() <= suffix.size() || name.compare(name.size() - suffix.size(), suffix.size(), suffix) != 0)
            continue;
        std::ifstream file(entry.path(), std::ios::binary);
        std::stringstream text;
        text << file.rdbuf();
        const std::string json = text.str();
        mods += std::string(mods.empty() ? "" : ",") + "\n    {\"id\": " + tour::JsonString(tour::FirstString(json, "id")) +
            ", \"name\": " + tour::JsonString(tour::FirstString(json, "name")) + ", \"version\": " +
            tour::JsonString(tour::FirstString(json, "modVersion")) + "}";
    }
    std::string settings;
    for (const char* id : {"jc2.panau-weather", "jc2.graphics-options", "jc2.asset-composition"})
        settings += std::string(settings.empty() ? "" : ",") + "\n    " + tour::JsonString(id) + ": " +
            SettingsJson(jc2::SettingsFile(gameRoot, id));
    std::ofstream out(run.folder / L"tour.json", std::ios::binary);
    out << "{\n  \"panauWeather\": " << tour::JsonString(MOD_VERSION) << ",\n  \"game\": " <<
        tour::JsonString(GameVersion()) << ",\n  \"mode\": " <<
        tour::JsonString(mode == tour::Mode::Full ? "Full" : "Quick") << ",\n  \"started\": " <<
        tour::JsonString(when) << ",\n  \"settleSeconds\": " << tour::kSettleSeconds << ",\n  \"mods\": [" << mods <<
        "\n  ],\n  \"settings\": {" << settings << "\n  }\n}\n";
    logFile.Write(out ? "Wrote tour.json with the game, mod versions and settings." :
        "Could not write tour.json.");
}

void StartTour(tour::Mode mode)
{
    run.steps = tour::Steps(mode);
    if (run.steps.empty())
        return;
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    wchar_t name[32];
    std::wcsftime(name, 32, L"Tour-%Y%m%d-%H%M%S", &local);
    run.folder = gameRoot / L"AssetComposition" / L"Captures" / name;
    std::error_code error;
    std::filesystem::create_directories(run.folder, error);
    if (error || _wfopen_s(&run.table, (run.folder / L"index.csv").c_str(), L"w") || !run.table)
    {
        logFile.Write("Test Tour could not create its capture folder.");
        jc2::ShowToast("Tour Failed: No Capture Folder", jc2::HudStatusIcon::Failure);
        return;
    }
    WriteTourManifest(mode, local);
    run.hour = Hour();
    run.from = state.from;
    run.to = state.to;
    run.remaining = state.remaining;
    run.target = state.target;
    run.transition = state.transition;
    run.biomes = state.biomes;
    run.cityShare = state.cityShare;
    std::fputs("step,file,output file,hdr file,weather,biome,hour,saved,cover,rain,snow,gloom,fog,distance,light,ground,box,wind,"
        "fall,veil,fog end,fog density,fog height,fog range,go fog,go clouds,go haze,go fog height\n", run.table);
    run.active = true;
    run.step = 0;
    run.saved = run.failed = 0;
    char line[512];
    std::snprintf(line, sizeof(line), "Test Tour %s started: %zu steps of %.0f s, saving to %s.",
        mode == tour::Mode::Full ? "Full" : "Quick", run.steps.size(), tour::kSettleSeconds,
        run.folder.string().c_str());
    logFile.Write(line);
    BeginTourStep();
}

std::filesystem::path TourShotPath()
{
    return run.folder / (tour::ShotStem(run.step, run.steps[run.step]) + L".png");
}

/// Takes the shot once the step has held long enough and the written values reached the look, then moves on.
void AdvanceTour(const Look& look, const Look& applied)
{
    if (!run.active)
        return;
    if (!run.capturing)
    {
        const bool settled = std::fabs(applied.cover - look.cover) < 0.01f &&
            std::fabs(applied.fogDensity - look.fogDensity) < 0.01f && std::fabs(applied.light - look.light) < 0.01f;
        if (state.elapsed - run.stepStart < tour::kSettleSeconds || !settled || run.snapBiomes)
            return;
        run.result = -1;
        run.outputResult = -1;
        run.hdr = jc2::DisplayHdr() != jc2::HdrMode::Off;
        const auto stem = run.folder / tour::ShotStem(run.step, run.steps[run.step]);
        if (!jc2::CaptureScene(TourShotPath().c_str(), &TourShotDone, &run.result) ||
            !jc2::CaptureOutput((stem.wstring() + L"-output.png").c_str(),
                run.hdr ? (stem.wstring() + L"-hdr.png").c_str() : nullptr, &TourShotDone, &run.outputResult))
        {
            logFile.Write("Asset Composition refused a tour screenshot. Asset Composition 0.19.0 or later is "
                "needed.");
            EndTour("Failed");
            return;
        }
        run.capturing = true;
        run.captureStart = state.elapsed;
        return;
    }
    const int result = run.result, outputResult = run.outputResult;
    if ((result < 0 || outputResult < 0) && state.elapsed - run.captureStart < tour::kCaptureTimeout)
        return;
    const bool saved = result == 1 && outputResult == 1;
    if (saved)
        ++run.saved;
    else
        ++run.failed;
    const auto& step = run.steps[run.step];
    const Fog& fog = state.writtenFog[Day];
    const auto& go = state.atmosphere;
    const bool sent = state.atmosphereSent;
    const auto stem = tour::ShotStem(run.step, step);
    const std::string output = outputResult == 1 ? Utf8(stem + L"-output.png") : std::string();
    const std::string hdr = outputResult == 1 && run.hdr ? Utf8(stem + L"-hdr.png") : std::string();
    std::fprintf(run.table, "%zu,%s,%s,%s,%s,%s,%02d:00,%s,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.2f,%.2f,%.2f,"
        "%.2f %.2f %.2f x%.2f,%.0f,%.5f,%.0f,%.0f,%.2f,%.2f,%.2f,%.2f\n", run.step + 1,
        TourShotPath().filename().string().c_str(), output.c_str(), hdr.c_str(), KindName(step.kind), BiomeName(step.biome), step.hour,
        saved ? "yes" : "no", applied.cover, applied.rain, applied.snow, applied.gloom, applied.fogDensity,
        applied.fogDistance, applied.light, applied.ground, applied.box, applied.wind, applied.fall, applied.veil.r,
        applied.veil.g, applied.veil.b, applied.whiten, fog.end, fog.density, fog.height, fog.range,
        sent ? go.fogDensity : 1.0f, sent ? go.cloudCoverage : -1.0f, sent ? go.haze : 1.0f,
        sent ? go.fogHeight : 1.0f);
    std::fflush(run.table);
    char line[256];
    std::snprintf(line, sizeof(line), "Tour shot %zu %s: %s, scene %s, output %s%s.", run.step + 1,
        saved ? "saved" : "failed", TourShotPath().filename().string().c_str(), result == 1 ? "saved" : "failed",
        outputResult == 1 ? "saved" : "failed", run.hdr ? " with HDR" : "");
    logFile.Write(line);
    if (++run.step >= run.steps.size())
        EndTour("Complete");
    else
        BeginTourStep();
}

/// Spreads particles spawned since the last frame through the box, and logs the spawn twice a second while
/// particleLogUntil runs.
void SpreadNewParticles(BYTE* precipitation)
{
    auto* particles = Field<weather::Particle*>(precipitation, PrecipitationParticles);
    const unsigned count = Field<unsigned>(precipitation, PrecipitationCount);
    const unsigned capacity = Field<unsigned>(precipitation, PrecipitationCapacity);
    if (!particles || count > capacity)
        return;
    if (count > state.particles)
    {
        const float centre[3]{Field<float>(precipitation, PrecipitationCamera),
                              Field<float>(precipitation, PrecipitationCamera + 4),
                              Field<float>(precipitation, PrecipitationCamera + 8)};
        weather::Spread(particles, state.particles, count, centre, Field<float>(precipitation, PrecipitationBox),
            state.random);
        state.spread += count - state.particles;
    }
    state.particles = count;
    if (state.elapsed > state.particleLogUntil || state.elapsed < state.nextParticleLog)
        return;
    state.nextParticleLog = state.elapsed + 0.5f;
    unsigned snow{};
    for (unsigned i = 0; i < count; ++i)
        snow += particles[i].type == 1;
    char line[200];
    std::snprintf(line, sizeof(line), "Precipitation: %u particles (%u snow) of %u, %u spread in 0.5 s, %s.", count, snow,
        static_cast<unsigned>(capacity * std::max(Field<float>(precipitation, PrecipitationIntensity),
            Field<float>(precipitation, PrecipitationStorm))), state.spread,
        Field<BYTE>(precipitation, PrecipitationSheltered) ? "under cover, not spawning" : "open sky");
    logFile.Write(line);
    state.spread = 0;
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

    if (const int request = cheats::TakeTour(); request >= 0)
    {
        const auto mode = static_cast<tour::Mode>(request);
        if (mode == tour::Mode::Off)
            EndTour("Cancelled");
        else if (run.active)
        {
            logFile.Write("Test Tour already running. Stop it before starting another.");
            jc2::ShowToast("Tour Running: Stop Tour First", jc2::HudStatusIcon::Warning);
        }
        else
            StartTour(mode);
    }
    if (state.elapsed >= state.nextSurvey)
    {
        state.nextSurvey = state.elapsed + 0.5f;
        Survey();
        if (run.snapBiomes)
        {
            run.snapBiomes = false;
            state.biomes = state.biomeTarget;
            state.instantAtmosphere = true;
        }
    }
    // Biomes blend over about 10 s, so flying across a border fades the lighting.
    state.biomes = Approach(state.biomes, state.biomeTarget, dt, 0.1f);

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
    }

    // Set Weather and the Test Tour hold a weather in every biome until Cycle is chosen, over scripted holds too.
    // Cycle then picks the next weather.
    // Set Weather and Set Time show at once, like a tour step.
    const bool cheatSnap = cheats::TakeInstant();
    if (cheatSnap)
        state.snap = true;
    const int want = TourStep() ? static_cast<int>(TourStep()->kind) : cheats::Current().weather;
    if (want != state.forced)
    {
        state.forced = want;
        if (state.forced >= 0)
        {
            state.particleLogUntil = state.elapsed + 5.0f;
            state.to = static_cast<Kind>(state.forced);
            state.started = true;
        }
        else
            state.remaining = 0;
    }
    const bool forced = state.forced >= 0;
    if (options.weather && !forced)
        Cycle(dt);
    const bool driveWeather = forced || (options.weather && !hold);
    BeginTransition({state.to, driveWeather, forced, options.lighting});
    state.snap = false;
    if (cheatSnap)
    {
        state.transition.progress = 1;
        state.instantAtmosphere = true;
    }
    state.transition.Advance(dt);
    Look look = Combine(state.biomes, state.to, state.to, 1, driveWeather, options.lighting, forced);
    // The game owns the cover while the weather is not driven, so a change back fades from the game's.
    if (!driveWeather)
        look.cover = cover;
    state.applied = state.transition.Apply(look);
    const Look& a = state.applied;
    // Rain washes the haze out, recovering over about 10 minutes.
    const float rainNow = std::clamp(a.rain * (1.0f - a.dust), 0.0f, 1.0f);
    state.washed = cheatSnap ? rainNow : std::max(rainNow, state.washed * std::exp(-dt / 600.0f));
    if (cheatSnap)
    {
        state.particleLogUntil = state.elapsed + 5.0f;
        char line[200];
        std::snprintf(line, sizeof(line), "Cheat applied at once: %s in %s at %05.2f h, cover %.2f, rain %.2f, snow "
            "%.2f, dust %.2f, fog x%.2f, light %.2f.", KindName(state.to), BiomeName(state.biomes.Dominant()), Hour(),
            a.cover, a.rain, a.snow, a.dust, a.fogDensity, a.light);
        logFile.Write(line);
    }

    if (driveWeather)
    {
        cover = a.cover;
        state.writtenCover = a.cover;
        Field<BYTE>(precipitation, PrecipitationOverride) = 1;
        Field<float>(precipitation, PrecipitationIntensity) = a.rain;
        Field<float>(precipitation, PrecipitationStorm) = weather::StormFor(a);
        Field<float>(precipitation, PrecipitationSnow) = a.snow;
        Field<float>(precipitation, PrecipitationBox) = std::clamp(a.box, 1.0f, StockBox);
        const float light = Field<float>(weatherObject, WeatherLight);
        drops = {a.wind, -15.0f * a.fall, a.wind / 4.0f, -a.fall, weather::DropColor(a, light)};
        if ((a.dust > 0.5f) != dusty)
        {
            dusty = a.dust > 0.5f;
            char line[160];
            std::snprintf(line, sizeof(line), dusty ? "Sand particles on: colour %.2f %.2f %.2f at light %.2f, wind "
                "%.1f m/s, fall %.1f m/s." : "Sand particles off.", drops.color.r, drops.color.g, drops.color.b, light,
                a.wind, a.fall);
            logFile.Write(line);
        }
        state.overriding = true;
        SpreadNewParticles(precipitation);
    }
    else if (state.overriding)
    {
        Field<BYTE>(precipitation, PrecipitationOverride) = 0;
        Field<float>(precipitation, PrecipitationBox) = StockBox;
        drops = {};
        dusty = false;
        state.overriding = false;
    }

    TakeStockTables(environment, weatherObject);
    WriteTables(environment, weatherObject, a);

    const float hour = Hour();
    // Heat shimmer: desert share, through the hottest hours, fading with cloud and rain.
    const float heat = std::clamp((hour - 9.0f) / 2.0f, 0.0f, 1.0f) * std::clamp((18.0f - hour) / 2.0f, 0.0f, 1.0f);
    shimmer::SetStrength(options.shimmer * state.biomes.share[static_cast<int>(Biome::Desert)] * heat *
        (1.0f - std::clamp(a.gloom * 1.5f, 0.0f, 1.0f)) * (1.0f - std::clamp(a.rain * 2.0f, 0.0f, 1.0f)));
    SendAtmosphere(a, driveWeather, heat * state.biomes.share[static_cast<int>(Biome::Desert)], hour);

    if (logFile.Enabled() && state.elapsed >= state.nextReport)
    {
        state.nextReport = state.elapsed + 10.0f;
        Report(a, hour);
    }
    AdvanceTour(look, a);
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
    {
        Field<float>(clock, ClockHour) = setHour;
        // The haze follows the hour, so the next atmosphere sent shows at once.
        state.instantAtmosphere = true;
    }
    const auto c = cheats::Current();
    // The Test Tour holds the clock for its shots.
    const bool freeze = c.freeze || run.active;
    if (!options.customClock && !freeze && c.speed == 1)
        return tick(clock);
    auto& scale = Field<float>(clock, ClockScale);
    const float hour = Field<float>(clock, ClockHour);
    const float stock = scale;
    const float rate = options.customClock ? BandRate(options.rates, hour) / BandRate(ClockRates{}, hour) : 1.0f;
    scale = freeze ? 0.0f : stock * rate * c.speed;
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

/// Points the precipitation step's speed operands and the precipitation colour operands at drops.
bool PointDropSpeeds()
{
    const struct
    {
        DWORD va;
        const float* value;
    } operands[]{{RainSideOperand, &drops.rainSide}, {RainFallOperand, &drops.rainFall},
                 {SnowSideOperand, &drops.snowSide}, {SnowFallOperand, &drops.snowFall},
                 {DropRedOperand, &drops.color.r}, {DropGreenOperand, &drops.color.g},
                 {DropBlueOperand, &drops.color.b}};
    for (const auto& operand : operands)
    {
        auto* target = At<BYTE*>(operand.va);
        DWORD protection{};
        if (!VirtualProtect(target, sizeof(DWORD), PAGE_EXECUTE_READWRITE, &protection))
            return false;
        const auto address = reinterpret_cast<DWORD>(operand.value);
        std::memcpy(target, &address, sizeof(address));
        VirtualProtect(target, sizeof(DWORD), protection, &protection);
    }
    FlushInstructionCache(GetCurrentProcess(), At<BYTE*>(RainSideOperand), SnowSideOperand + 4 - RainSideOperand);
    FlushInstructionCache(GetCurrentProcess(), At<BYTE*>(DropGreenOperand), DropBlueOperand + 4 - DropGreenOperand);
    return true;
}

bool Install()
{
    ReadOptions();
    ChainSites();
    jc2::HookTiming timing;
    const bool hooked = jc2::WriteGameplayPatches(game, patches, true, timing);
    logFile.Write(hooked ? "Hooked the clock tick and the environment update." :
        "Could not write the clock and environment call sites. Weather stays stock.");
    logFile.Write(PointDropSpeeds() ? "Pointed the rain and snow particle speeds and colour at the weather." :
        "Could not write the rain and snow particle speeds and colour. They stay stock.");
    auto** slot = At<void**>(DayCycleSlotVa);
    nextDayCycle = *slot;
    if (nextDayCycle != At<void*>(DayCycleVa))
        logFile.Write("The day cycle event handler is already replaced. Chained to it.");
    logFile.Write(jc2::ReplaceCallback(slot, nextDayCycle, reinterpret_cast<void*>(&DayCycle)) ?
        "Hooked the day cycle event." : "Could not hook the day cycle event. Scripted weather holds for 20 s only.");
    logFile.Write(shimmer::Install(game, [](const char* message) { logFile.Write(message); }) ?
        "Registered the heat shimmer pass." : "Could not register the heat shimmer pass. Check Asset Composition "
        "0.19.0 or later.");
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
    gameRoot = root;
    ini = jc2::SettingsFile(root, "jc2.panau-weather");
    game = reinterpret_cast<BYTE*>(GetModuleHandleW(nullptr));
    logFile.Begin((root / L"PanauWeather.log").c_str(), jc2::logging::Enabled(ini.c_str(), L"General"));
    logFile.Write("Panau Weather " MOD_VERSION " loaded.");
    logFile.Write(cheats::Register([](const char* line) { logFile.Write(line); }) ? "Cheat menu page added." :
        "Could not add the cheat menu page. Panau Weather needs Asset Composition 0.21.0 or later.");
    jc2::QueueStartup("PanauWeather::Install", [] { return Install(); }, logFile.Enabled() ? logFile.Path() : nullptr);
}
