#include "../src/Atmosphere.h"
#include "../src/Lighting.h"
#include "../src/Manifest.h"
#include "../src/Particles.h"
#include "../src/Tour.h"
#include <cstdio>
#include <cstring>

using namespace weather;

namespace
{
int failures{};

void Check(bool condition, const char* name)
{
    if (!condition)
    {
        std::printf("FAIL %s\n", name);
        ++failures;
    }
}

bool Near(float a, float b, float tolerance)
{
    return std::fabs(a - b) <= tolerance;
}

float Wrapped(const ClockRates& rates, float from, float to)
{
    float seconds{};
    for (float hour = from; hour < to; hour += 1.0f / 60.0f)
        seconds += (1.0f / 60.0f) / BandRate(rates, std::fmod(hour + 1.0f / 120.0f, 24.0f));
    return seconds;
}

void Clock()
{
    const ClockRates stock;
    Check(Near(SecondsBetween(stock, 6, 18) / 60.0f, 41.6f, 0.3f), "stock day is 41.6 minutes");
    Check(Near(Wrapped(stock, 18, 30) / 60.0f, 8.0f, 0.2f), "stock night is 8 minutes");
    const auto rates = RatesFor(30, 15);
    Check(Near(SecondsBetween(rates, 6, 18) / 60.0f, 30.0f, 0.3f), "day length 30 minutes");
    Check(Near(Wrapped(rates, 18, 30) / 60.0f, 15.0f, 0.2f), "night length 15 minutes");
    Check(BandRate(rates, 6.5f) < BandRate(rates, 9.0f), "golden hours run slower than the day");
    const auto vanilla = RatesFor(0, 0);
    Check(vanilla.night == stock.night && vanilla.noon == stock.noon, "zero keeps the stock rates");
    const auto nightOnly = RatesFor(0, 20);
    Check(nightOnly.day == stock.day && Near(Wrapped(nightOnly, 18, 30) / 60.0f, 20.0f, 0.2f), "night only");
}

void Selection()
{
    for (int b = 0; b < kBiomes; ++b)
    {
        int counts[kKinds]{};
        for (int i = 0; i < 1000; ++i)
            ++counts[static_cast<int>(PickKind(static_cast<Biome>(b), 1, 12, Kind::Count, (i + 0.5f) / 1000.0f))];
        Check(counts[static_cast<int>(Kind::Clear)] > 150, "clear is common everywhere");
        const auto biome = static_cast<Biome>(b);
        if (biome == Biome::Snow)
            Check(counts[static_cast<int>(Kind::Snowfall)] + counts[static_cast<int>(Kind::Blizzard)] > 300,
                "snow biome snows often");
        if (biome == Biome::Desert)
            Check(counts[static_cast<int>(Kind::Sandstorm)] > 100 && counts[static_cast<int>(Kind::Rain)] < 50,
                "desert has sandstorms and little rain");
        if (biome != Biome::Snow)
            Check(counts[static_cast<int>(Kind::Snowfall)] == 0, "no snowfall outside snow");
    }
    int rare{}, often{};
    for (int i = 0; i < 1000; ++i)
    {
        rare += IsBad(PickKind(Biome::Temperate, 0.5f, 12, Kind::Count, (i + 0.5f) / 1000.0f));
        often += IsBad(PickKind(Biome::Temperate, 2.0f, 12, Kind::Count, (i + 0.5f) / 1000.0f));
    }
    Check(rare < often, "bad weather scales the odds");
    int morningFog{}, afternoonFog{};
    for (int i = 0; i < 1000; ++i)
    {
        morningFog += PickKind(Biome::Temperate, 1, 6, Kind::Count, (i + 0.5f) / 1000.0f) == Kind::Fog;
        afternoonFog += PickKind(Biome::Temperate, 1, 15, Kind::Count, (i + 0.5f) / 1000.0f) == Kind::Fog;
    }
    Check(morningFog > afternoonFog * 3, "fog favours the morning");
    Check(PickKind(Biome::Temperate, 1, 12, Kind::Clear, 0.0f) == Kind::Clear, "roll 0 picks the first type");
}

void Mapping()
{
    Check(LocalKind(Kind::Rain, Biome::Snow) == Kind::Snowfall, "rain falls as snow");
    Check(LocalKind(Kind::Thunderstorm, Biome::Snow) == Kind::Blizzard, "storms are blizzards in snow");
    Check(LocalKind(Kind::Thunderstorm, Biome::Desert) == Kind::Sandstorm, "storms are sandstorms in desert");
    Check(LocalKind(Kind::Snowfall, Biome::Jungle) == Kind::Rain, "snowfall is rain in the jungle");
    Check(LocalKind(Kind::Sandstorm, Biome::City) == Kind::Overcast, "sandstorm is overcast in the city");
    Check(KindLook(Kind::Thunderstorm).rain >= 0.9f, "thunderstorms reach the lightning threshold");
}

Biomes Only(Biome biome);

void Forced()
{
    const Look snow = Combine(Only(Biome::Jungle), Kind::Snowfall, Kind::Snowfall, 1, true, true, true);
    Check(snow.snow > 0.99f && snow.rain > 0.5f, "forced snowfall snows in the jungle");
    const Look blizzard = Combine(Only(Biome::Temperate), Kind::Blizzard, Kind::Blizzard, 1, true, true, true);
    const Look storm = Combine(Only(Biome::Temperate), Kind::Thunderstorm, Kind::Thunderstorm, 1, true, true, true);
    Check(blizzard.snow > 0.99f && blizzard.wind > storm.wind && blizzard.box <= KindLook(Kind::Snowfall).box &&
        blizzard.fall > KindLook(Kind::Snowfall).fall,
        "forced blizzard is dense, windy snow");
    const Look sand = Combine(Only(Biome::Temperate), Kind::Sandstorm, Kind::Sandstorm, 1, true, true, true);
    Check(sand.veil.r > sand.veil.b + 0.25f && sand.whiten > 0.5f && sand.ground > 0.5f && sand.fogDistance < 0.2f,
        "forced sandstorm is tan ground haze");
    Check(Combine(Only(Biome::Temperate), Kind::Sandstorm, Kind::Sandstorm, 1, true, true).tint.b > 0.9f,
        "the cycle keeps sandstorms in the desert");
    const Look rain = KindLook(Kind::Rain);
    Check(rain.box < 3 && rain.fall > 1 && storm.rain > rain.rain && storm.box < rain.box, "storms pour harder");
    Check(KindLook(Kind::Fog).ground == 1, "fog weather is ground fog");
}

void Tours()
{
    const auto quick = tour::Steps(tour::Mode::Quick);
    Check(quick.size() == 4u * kKinds, "quick tour is every weather at four hours");
    Check(quick.front().hour == 13 && quick.back().hour == 0, "quick tour runs noon first");
    Check(tour::Steps(tour::Mode::Full).size() == 4u * kKinds + (kBiomes - 1u) * kKinds, "full tour adds each biome");
    Check(tour::Steps(tour::Mode::Off).empty(), "off has no steps");
    Check(tour::ShotStem(2, {Kind::Overcast, Biome::Temperate, 8}) == L"003-Overcast-Temperate-0800",
        "shots are named by step, weather, biome and hour");
    Check(tour::HomeBiome(Kind::Blizzard) == Biome::Snow && tour::HomeBiome(Kind::Sandstorm) == Biome::Desert,
        "tours shoot snow and sand in their biomes");
    Check(quick.size() * tour::kSettleSeconds < 360, "quick tour takes a few minutes");
    Check(tour::kSettleSeconds >= 3, "shots wait for particles to settle");
    const std::string json = "{\"id\" : \"jc2.graphics-options\", \"modVersion\":\"0.10.3\", \"settings\":[{\"name\":\"x\"}]}";
    Check(tour::FirstString(json, "modVersion") == "0.10.3" && tour::FirstString(json, "id") == "jc2.graphics-options",
        "manifest reads mod versions");
    Check(tour::FirstString(json, "missing").empty(), "manifest skips missing keys");
    Check(tour::JsonString("a\"b\\c") == "\"a\\\"b\\\\c\"", "manifest escapes text");
}

void Blending()
{
    Biomes half;
    half.share[static_cast<int>(Biome::Temperate)] = 0.5f;
    half.share[static_cast<int>(Biome::Snow)] = 0.5f;
    const Look rain = Combine(half, Kind::Rain, Kind::Rain, 1, true, true);
    Check(Near(rain.snow, 0.5f, 0.05f), "half snow biome gives half snow");
    Check(rain.rain > 0.5f, "precipitation in both halves");
    const Look neutral = Combine(Biomes{}, Kind::Clear, Kind::Thunderstorm, 0, false, false);
    Check(neutral.cover == 1 && neutral.fogDensity == 1 && neutral.light == 1 && neutral.tint.r == 1, "neutral look");
    const Look mid = Combine(Biomes{}, Kind::Clear, Kind::Overcast, 0.5f, true, true);
    Check(mid.cover > KindLook(Kind::Clear).cover && mid.cover < KindLook(Kind::Overcast).cover, "transitions blend");
    Biomes desert;
    desert.share[0] = 0;
    desert.share[static_cast<int>(Biome::Desert)] = 1;
    Check(Combine(desert, Kind::Rain, Kind::Rain, 1, true, true).tint.b < 1, "desert rain is warm");
    Check(Combine(desert, Kind::Clear, Kind::Clear, 1, false, true).tint.b == 1, "a clear desert keeps the stock tint");
    Biomes towards = Approach(Biomes{}, desert, 1, 0.1f);
    Check(Near(towards.share[static_cast<int>(Biome::Desert)], 0.1f, 1e-5f), "biomes blend over time");
}

void Transitions()
{
    const Look clear = KindLook(Kind::Clear), storm = KindLook(Kind::Thunderstorm);
    Transition change;
    change.Begin(clear, 60);
    Look at = change.Apply(storm);
    Check(at.cover == clear.cover && at.rain == clear.rain && at.fogDensity == clear.fogDensity,
        "a change starts from the shown look");
    change.Advance(30);
    at = change.Apply(storm);
    Check(Near(change.progress, 0.5f, 1e-5f), "progress follows the duration");
    Check(at.cover > clear.cover + 0.8f * (storm.cover - clear.cover) && at.cover < storm.cover,
        "clouds mostly built half way");
    Check(at.rain > 0 && at.rain < 0.2f * storm.rain, "rain only starting half way");
    Check(at.fogDensity > clear.fogDensity && at.fogDensity < storm.fogDensity, "fog thickening half way");
    change.Advance(30);
    at = change.Apply(storm);
    Check(change.progress == 1 && at.cover == storm.cover && at.rain == storm.rain && at.light == storm.light,
        "a change ends on the target");
    const Look easing = Blend(storm, clear, 0.5f);
    Check(easing.rain < 0.1f * storm.rain && easing.cover > clear.cover + 0.8f * (storm.cover - clear.cover),
        "rain stops before the clouds clear");
    const Look snowing = Blend(clear, KindLook(Kind::Snowfall), 0.5f);
    Check(snowing.rain > 0 && snowing.snow == 1, "first particles of snowfall are snow");
    const Look sand = Blend(KindLook(Kind::Sandstorm), clear, 0.3f);
    Check(sand.dust == 1, "last particles of a sandstorm are sand");
    Transition tour;
    tour.Begin(clear, TransitionSeconds(120, true));
    Check(tour.progress == 1 && tour.Apply(storm).rain == storm.rain, "the tour switches at once");
    Transition instant;
    instant.Begin(clear, TransitionSeconds(0, false));
    Check(instant.Apply(storm).cover == storm.cover, "instant setting switches at once");
    Check(TransitionSeconds(60, false) == 60, "the setting sets the duration");
}

GraphicsOptionsAtmosphereV4 AirOf(Biome biome, Kind kind, float heat = 0, float washed = 0);

void Precipitation()
{
    const auto clear = AirOf(Biome::Temperate, Kind::Clear);
    Check(clear.precipitation == 0 && clear.windSpeed == 4, "clear is dry and calm");
    const auto storm = AirOf(Biome::Temperate, Kind::Thunderstorm);
    Check(storm.precipitation >= 0.95f && storm.snowShare == 0 && storm.dustShare == 0 && storm.windSpeed == 16,
        "thunderstorms pour rain in a storm wind");
    const auto blizzard = AirOf(Biome::Snow, Kind::Blizzard);
    Check(blizzard.snowShare > 0.99f && blizzard.dustShare == 0 && blizzard.windSpeed == 18, "blizzards send snow");
    const auto sand = AirOf(Biome::Desert, Kind::Sandstorm);
    Check(sand.dustShare > 0.99f && sand.snowShare < 0.01f && sand.windSpeed == 14, "sandstorms send dust, not snow");
    Check(AirOf(Biome::Temperate, Kind::Fog).windSpeed == 2, "fog is still");
    const auto stock = AtmosphereFor(KindLook(Kind::Rain), false, 0, 0);
    Check(stock.precipitation < 0 && stock.windSpeed < 0, "undriven weather follows the game");
    const auto half = AtmosphereFor(Blend(Combine(Only(Biome::Temperate), Kind::Clear, Kind::Clear, 1, true, true),
        Combine(Only(Biome::Temperate), Kind::Thunderstorm, Kind::Thunderstorm, 1, true, true), 0.5f), true, 0, 0);
    Check(half.windSpeed > 4 && half.windSpeed < 16 && half.precipitation > 0 && half.precipitation < 0.2f,
        "wind and precipitation blend in a change");
    Check(storm.size == sizeof(GraphicsOptionsAtmosphereV4), "atmosphere is V4");
    Check(storm.flags == 0, "weather changes ease in Graphics Options");
    Check(AtmosphereFor(KindLook(Kind::Rain), true, 0, 0, 1, 0, TransitionSeconds(60, true) <= 0).flags ==
        GRAPHICS_OPTIONS_ATMOSPHERE_INSTANT, "tour steps show at once in Graphics Options");
    Check(AtmosphereFor(KindLook(Kind::Rain), true, 0, 0, 1, 0, TransitionSeconds(0, false) <= 0).flags ==
        GRAPHICS_OPTIONS_ATMOSPHERE_INSTANT, "instant setting shows at once in Graphics Options");
}

Biomes Only(Biome biome)
{
    Biomes biomes;
    biomes.share[0] = 0;
    biomes.share[static_cast<int>(biome)] = 1;
    return biomes;
}

GraphicsOptionsAtmosphereV4 AirOf(Biome biome, Kind kind, float heat, float washed)
{
    return AtmosphereFor(Combine(Only(biome), kind, kind, 1, true, true), true, heat, washed);
}

void Atmosphere()
{
    const auto clear = AirOf(Biome::Temperate, Kind::Clear);
    Check(clear.size == sizeof(clear), "atmosphere size");
    Check(clear.cloudCoverage < 0.3f && clear.fogColorWeight == 0 && clear.fogDensity == 1 && clear.haze == 1,
        "clear temperate is light cloud and stock fog");
    const auto storm = AirOf(Biome::Jungle, Kind::Thunderstorm);
    Check(storm.cloudCoverage >= 0.95f && storm.fogColorWeight > 0.6f && storm.fogColor[0] < 0.5f &&
        Near(storm.fogColor[0], storm.fogColor[2], 0.1f), "storms are overcast and grey");
    Check(AirOf(Biome::Temperate, Kind::Overcast).cloudCoverage > 0.7f, "overcast is high cloud");
    const auto fog = AirOf(Biome::Temperate, Kind::Fog);
    Check(fog.cloudCoverage > 0.4f && fog.cloudCoverage < 0.7f && fog.fogDensity > 30 && fog.haze > 1.5f,
        "fog is medium cloud, dense and hazy");
    Check(fog.fogHeight <= 0.3f && fog.fogHeight >= 0.05f, "fog weather settles low");
    Check(clear.fogHeight == 1 && clear.fogDensity == 1, "clear keeps the stock fog height");
    Check(AirOf(Biome::Snow, Kind::Blizzard).fogHeight < 0.5f && AirOf(Biome::Desert, Kind::Sandstorm).fogHeight < 0.5f,
        "blizzards and sandstorms sit low");
    const auto rainy = AirOf(Biome::Temperate, Kind::Rain);
    Check(rainy.fogDensity > 1 && rainy.fogDensity < 10 && rainy.fogHeight > 0.6f, "rain thickens the fog a little");
    Check(AirOf(Biome::Desert, Kind::Sandstorm).fogDensity <= 50, "fog density stays in range");
    const auto snow = AirOf(Biome::Snow, Kind::Rain);
    Check(snow.fogColor[0] > 0.8f && snow.fogColor[2] > 0.8f && snow.fogColorWeight > 0.3f && snow.fogDensity > 1.5f,
        "snowfall fog is white and thick");
    const auto desert = AirOf(Biome::Desert, Kind::Overcast), grey = AirOf(Biome::Temperate, Kind::Overcast);
    Check(desert.fogColor[0] - desert.fogColor[2] > grey.fogColor[0] - grey.fogColor[2] && desert.haze > grey.haze,
        "overcast desert fog is warmer and hazier");
    Check(AirOf(Biome::Desert, Kind::Clear).haze == 1, "a clear desert keeps the stock haze out of the heat");
    Check(AirOf(Biome::Desert, Kind::Clear, 1).haze > AirOf(Biome::Desert, Kind::Clear).haze, "heat raises the haze");
    const auto city = AirOf(Biome::City, Kind::Clear);
    Check(city.fogColor[0] >= city.fogColor[1] && city.fogColor[1] > city.fogColor[2], "city smog is yellow grey");
    Check(AirOf(Biome::Temperate, Kind::Clear, 0, 1).haze < clear.haze, "rain washes the haze out");
    const auto sand = AirOf(Biome::Desert, Kind::Sandstorm);
    Check(sand.cloudCoverage < 0.1f && sand.fogColorWeight >= 0.7f && sand.fogColorWeight <= 0.9f,
        "sandstorms are dust, not clouds");
    Check(AirOf(Biome::Temperate, Kind::Fog).fogColorWeight >= 0.95f, "fog sets the height fog colour");
    Check(sand.fogColor[0] > sand.fogColor[2] + 0.1f && sand.fogColor[0] < sand.fogColor[2] + 0.2f &&
        sand.fogColor[2] > 0.55f && sand.haze > 1.5f &&
        sand.haze < 3 && sand.fogDensity < 30, "sandstorm dust is pale tan and thinner than fog");

    const Color noon = FogLight(12), dusk = FogLight(18.5f), dawn = FogLight(6.2f), midnight = FogLight(0);
    Check(noon.r == 1 && noon.g == 1 && noon.b == 1, "day fog keeps its colour");
    Check(dusk.r > dusk.b + 0.2f && dawn.r > dawn.b + 0.2f && dusk.r < 1, "dawn and dusk fog is warm and dimmer");
    Check(midnight.b > midnight.r && midnight.b < 0.25f && FogLight(23.5f).b == midnight.b, "night fog is dim blue");
    const auto nightFog = AtmosphereFor(Combine(Only(Biome::Temperate), Kind::Fog, Kind::Fog, 1, true, true), true, 0, 0,
        0.8f, 0.6f, false, 19.9f);
    Check(nightFog.fogColor[0] < 0.2f && nightFog.fogColor[2] > nightFog.fogColor[0] && nightFog.fogDensity == fog.fogDensity,
        "fog at 19:53 is dark and blue, as thick as by day");

    Biomes half;
    half.share[0] = 0.5f;
    half.share[static_cast<int>(Biome::Snow)] = 0.5f;
    const auto mixed = AtmosphereFor(Combine(half, Kind::Overcast, Kind::Overcast, 1, true, true), true, 0, 0);
    const auto snowOvercast = AirOf(Biome::Snow, Kind::Overcast);
    Check(mixed.fogColor[2] > grey.fogColor[2] && mixed.fogColor[2] < snowOvercast.fogColor[2],
        "biomes blend the fog colour");
    const auto fading = AtmosphereFor(Combine(Only(Biome::Temperate), Kind::Clear, Kind::Overcast, 0.5f, true, true),
        true, 0, 0);
    Check(fading.cloudCoverage > clear.cloudCoverage && fading.cloudCoverage < 0.8f, "weather changes blend clouds");
    const auto held = AtmosphereFor(Combine(Only(Biome::Snow), Kind::Clear, Kind::Clear, 1, false, true), false, 0, 0);
    Check(held.cloudCoverage < 0 && held.fogColorWeight == 0, "without the cycle clouds follow the game's rain");
    const auto stock = AtmosphereFor(Combine(Biomes{}, Kind::Clear, Kind::Clear, 1, false, false), false, 0, 0);
    Check(stock.fogDensity == 1 && stock.fogColorWeight == 0 && stock.haze == 1 && stock.cloudCoverage < 0 &&
        stock.fogHeight == 1,
        "vanilla is the stock atmosphere");
}

/// Every weather in every biome at night, dawn, midday and dusk, against the range each should send.
void AtmosphereTable()
{
    char name[160];
    for (int k = 0; k < kKinds; ++k)
        for (int b = 0; b < kBiomes; ++b)
            for (const float hour : {0.0f, 7.0f, 13.0f, 19.0f})
            {
                const auto kind = static_cast<Kind>(k);
                const auto biome = static_cast<Biome>(b);
                const Look look = Combine(Only(biome), kind, kind, 1, true, true);
                const float heat = biome == Biome::Desert && hour == 13 ? 1.0f : 0.0f;
                const auto air = AtmosphereFor(look, true, heat, 0, 0.8f, 0.6f, false, hour);
                std::snprintf(name, sizeof(name), "%s in %s at %02.0f:00", KindName(kind), BiomeName(biome), hour);
                const auto check = [&](bool condition, const char* what) {
                    char line[224];
                    std::snprintf(line, sizeof(line), "%s: %s", name, what);
                    Check(condition, line);
                };
                check(air.fogDensity >= 0 && air.fogDensity <= 50 && air.haze >= 0 && air.haze <= 10 &&
                    air.fogColorWeight >= 0 && air.fogColorWeight <= 1, "values in range");
                check(std::max({air.fogColor[0], air.fogColor[1], air.fogColor[2]}) <= 1, "fog colour in range");
                if (hour == 0)
                    check(std::max({air.fogColor[0], air.fogColor[1], air.fogColor[2]}) <= 0.2f, "night fog is dim");
                if (kind == Kind::Clear || kind == Kind::Cloudy)
                {
                    check(look.fogDensity <= 1 && look.fogDistance >= 1, "game fog at or below stock");
                    check(air.fogDensity <= 1.0001f, "height fog at or below stock");
                    check(air.haze <= (biome == Biome::Desert ? 1.15f : 1.0f) + 1e-4f, "haze at or below stock");
                    check(air.fogColorWeight <= (biome == Biome::City ? 0.15f : 0.0f), "fog takes the sky colour");
                }
                const Kind local = LocalKind(kind, biome);
                if (local == Kind::Rain || local == Kind::Thunderstorm || local == Kind::Snowfall ||
                    local == Kind::Blizzard || local == Kind::Fog)
                    check(air.fogDensity > 1.5f && look.fogDistance < 1, "bad weather thickens the fog");
                if (local == Kind::Fog)
                    check(air.fogDensity > 20 && air.fogHeight < 0.3f, "fog lies thick and low");
            }
}

void Tables()
{
    float stock[kRows * 4], out[kRows * 4];
    for (int row = 0; row < kRows; ++row)
    {
        const float level = row < kHours ? 0.2f : row < 2 * kHours ? 0.05f : 0.6f;
        for (int i = 0; i < 4; ++i)
            stock[row * 4 + i] = i == 2 ? level * 2 : level;
    }
    TintColors(stock, out, Look{});
    Check(std::memcmp(stock, out, sizeof(stock)) == 0, "neutral look keeps the colours");
    Look gloomy;
    gloomy.gloom = 1;
    TintColors(stock, out, gloomy);
    Check(Near(out[0], 0.05f, 1e-5f) && Near(out[kHours * 4], 0.05f, 1e-5f), "gloom uses the rain colours");
    Look white;
    white.whiten = 1;
    TintColors(stock, out, white);
    Check(Near(out[0], out[1], 1e-5f) && Near(out[1], out[2], 1e-5f), "whiten removes the tint");

    Fog fog[FogSets], scaled[FogSets];
    for (int set = 0; set < FogSets; ++set)
        fog[set] = {{1, 1, 1, 1}, 200, 12000, 0.001f * (set + 1), -1800, 3000};
    ScaleFog(fog, scaled, Look{}, 300);
    Check(std::memcmp(fog, scaled, sizeof(fog)) == 0, "neutral look keeps the fog");
    Look thick;
    thick.fogDensity = 100;
    thick.fogDistance = 0.001f;
    ScaleFog(fog, scaled, thick, 300);
    Check(scaled[Day].density <= 0.05f && scaled[Day].end >= 250 && scaled[Day].start <= scaled[Day].end * 0.5f,
        "fog stays in range");
    Look ground;
    ground.ground = 1;
    ScaleFog(fog, scaled, ground, 300);
    Check(Near(scaled[Night].height, 300 + kGroundFogTop, 1e-3f) && Near(scaled[Day].range, kGroundFogRange, 1e-3f),
        "ground fog sits on the camera");
    ground.ground = 0.5f;
    ScaleFog(fog, scaled, ground, 300);
    Check(scaled[Day].height > -1800 && scaled[Day].height < 340, "ground fog blends");
}

void Stock()
{
    float stock[kRows * 4], out[kRows * 4];
    for (int i = 0; i < kRows * 4; ++i)
        stock[i] = 0.05f + 0.4f * static_cast<float>((i * 7) % 11) / 11.0f;
    const Look clear = Combine(Only(Biome::Temperate), Kind::Clear, Kind::Clear, 1, true, true);
    TintColors(stock, out, clear);
    constexpr int hours[]{0, 8, 13, 19};
    bool same = true;
    for (const int hour : hours)
        for (int set = 0; set < 3; ++set)
            for (int i = 0; i < 4; ++i)
                same = same && out[(set * kHours + hour) * 4 + i] == stock[(set * kHours + hour) * 4 + i];
    Check(same, "clear temperate keeps the stock colours at every hour");
    Check(clear.light == 1 && clear.ground == 0 && clear.fogDensity == 1 && clear.fogDistance == 1,
        "clear temperate keeps the stock sun and fog");
    Fog fog[FogSets], scaled[FogSets];
    for (int set = 0; set < FogSets; ++set)
        fog[set] = {{0.4f, 0.5f, 0.6f, 1}, 200, 12000, 0.001f, -1806, 3006};
    ScaleFog(fog, scaled, clear, 120);
    Check(std::memcmp(fog, scaled, sizeof(fog)) == 0, "clear temperate keeps the stock fog");
    for (int k = 0; k < kKinds; ++k)
    {
        const Look look = KindLook(static_cast<Kind>(k));
        Check(look.tint.b <= look.tint.r && look.tint.b <= look.tint.g && look.veil.b <= look.veil.r,
            "no weather tints blue");
    }
}

// Stock noon sky from the colour tables: saturated blue.
void SkyRow(float* table)
{
    for (int row = 0; row < kRows; ++row)
    {
        table[row * 4] = 0.051f;
        table[row * 4 + 1] = 0.334f;
        table[row * 4 + 2] = 0.415f;
        table[row * 4 + 3] = 1;
    }
}

void SpreadParticles()
{
    Particle store[100]{};
    for (auto& p : store)
        p = {7, 7, 7, 1, 1, 2, 3};
    std::mt19937 random{1};
    const float centre[3]{100, 250, -50};
    Spread(store, 10, 90, centre, 2, random);
    bool inside = true, kept = true, spread = false;
    for (int i = 0; i < 100; ++i)
    {
        const auto& p = store[i];
        if (i < 10 || i >= 90)
            kept = kept && p.x == 7 && p.y == 7 && p.z == 7;
        else
        {
            inside = inside && std::fabs(p.x - 100) <= 2 && std::fabs(p.y - 250) <= 2 && std::fabs(p.z + 50) <= 2;
            spread = spread || std::fabs(p.y - 250) < 0.5f;
        }
        kept = kept && p.spin == 1 && p.type == 1 && p.snowSprite == 2 && p.rainSprite == 3;
    }
    Check(inside && spread, "new particles fill the box, not a shell");
    Check(kept, "spreading leaves older particles and their type alone");
}

void Dust()
{
    const Look sand = Combine(Only(Biome::Desert), Kind::Sandstorm, Kind::Sandstorm, 1, true, true, true);
    Check(sand.dust > 0.99f && sand.snow > 0.99f && sand.rain > 0.5f, "sandstorms blow sand particles");
    Check(sand.wind > 8 && sand.fall < 0.5f && sand.box < 2, "sand blows sideways, dense near the camera");
    Check(StormFor(sand) == 0 && StormFor(KindLook(Kind::Thunderstorm)) > 0, "sand brings no lightning");
    const Color dust = DropColor(sand);
    Check(dust.r > dust.g && dust.g > dust.b, "sand particles are tan");
    const Color noon = DropColor(sand, 0.6f);
    Check(std::fabs(noon.r * 2.4f - kDustPeak) < 0.001f && std::fabs(noon.b / noon.r - dust.b / dust.r) < 0.001f,
        "bright light keeps sand tan instead of white");
    const Color snowNoon = DropColor(KindLook(Kind::Snowfall), 0.6f);
    Check(snowNoon.r > 0.9f, "bright light leaves snow alone");
    for (const Kind kind : {Kind::Rain, Kind::Thunderstorm, Kind::Clear})
    {
        const Color color = DropColor(KindLook(kind));
        Check(color.r == kStockDrops.r && color.g == kStockDrops.g && color.b == kStockDrops.b,
            "rain keeps the stock colour");
    }
    for (const Kind kind : {Kind::Snowfall, Kind::Blizzard})
    {
        const Color color = DropColor(KindLook(kind));
        Check(color.r > 0.9f && color.g > 0.9f && color.b - color.r < 0.1f, "snowflakes are white");
    }
    const Look fading = Combine(Only(Biome::Desert), Kind::Sandstorm, Kind::Clear, 0.5f, true, true, true);
    Check(fading.dust > 0.2f && fading.dust < 0.8f, "sand fades with the weather");
}

void Veils()
{
    float stock[kRows * 4], out[kRows * 4];
    SkyRow(stock);
    TintColors(stock, out, Combine(Only(Biome::Desert), Kind::Sandstorm, Kind::Sandstorm, 1, true, true, true));
    Check(out[0] > out[1] && out[1] > out[2] && out[0] > 0.25f, "sandstorm turns the blue sky tan");
    TintColors(stock, out, Combine(Only(Biome::Temperate), Kind::Fog, Kind::Fog, 1, true, true, true));
    const float fogHigh = std::max({out[0], out[1], out[2]}), fogLow = std::min({out[0], out[1], out[2]});
    Check(fogHigh - fogLow < 0.1f && fogLow > 0.2f, "fog is grey-white");
    TintColors(stock, out, Combine(Only(Biome::Temperate), Kind::Overcast, Kind::Overcast, 1, true, true, true));
    Check(std::max({out[0], out[1], out[2]}) - std::min({out[0], out[1], out[2]}) < 0.2f, "overcast greys the sky");
    TintColors(stock, out, Combine(Only(Biome::Temperate), Kind::Cloudy, Kind::Cloudy, 1, true, true, true));
    Check(out[2] > out[0] + 0.15f, "cloudy keeps a blue sky");
    const Look half = Combine(Only(Biome::Desert), Kind::Clear, Kind::Sandstorm, 0.5f, true, true, true);
    Check(half.veil.r > half.veil.b + 0.2f && half.whiten > 0.2f && half.whiten < 0.7f, "dust fades in with its own hue");
    const Look snow = Combine(Only(Biome::Snow), Kind::Clear, Kind::Clear, 1, true, true);
    Check(snow.veil.r == 1 && snow.veil.b == 1, "snow whitens to white");
    const Look snowfall = KindLook(Kind::Snowfall);
    Check(snowfall.rain >= 0.99f && snowfall.box < 3 && snowfall.fall > 1, "snowfall fills the air");
}
}

int main()
{
    Clock();
    Selection();
    Mapping();
    Forced();
    Tours();
    Blending();
    Transitions();
    Atmosphere();
    AtmosphereTable();
    Precipitation();
    Tables();
    Stock();
    Veils();
    Dust();
    SpreadParticles();
    if (!failures)
        std::printf("All checks passed.\n");
    return failures ? 1 : 0;
}
