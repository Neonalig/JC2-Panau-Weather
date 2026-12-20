#include "../src/Atmosphere.h"
#include "../src/Lighting.h"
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

void Blending()
{
    Biomes half;
    half.share[static_cast<int>(Biome::Temperate)] = 0.5f;
    half.share[static_cast<int>(Biome::Snow)] = 0.5f;
    const Look rain = Combine(half, Kind::Rain, Kind::Rain, 1, true, true);
    Check(Near(rain.snow, 0.5f, 0.01f), "half snow biome gives half snow");
    Check(rain.rain > 0.5f, "precipitation in both halves");
    const Look neutral = Combine(Biomes{}, Kind::Clear, Kind::Thunderstorm, 0, false, false);
    Check(neutral.cover == 1 && neutral.fogDensity == 1 && neutral.light == 1 && neutral.tint.r == 1, "neutral look");
    const Look mid = Combine(Biomes{}, Kind::Clear, Kind::Overcast, 0.5f, true, true);
    Check(mid.cover > KindLook(Kind::Clear).cover && mid.cover < KindLook(Kind::Overcast).cover, "transitions blend");
    Biomes desert;
    desert.share[0] = 0;
    desert.share[static_cast<int>(Biome::Desert)] = 1;
    Check(Combine(desert, Kind::Clear, Kind::Clear, 1, false, true).tint.b < 1, "desert is warm");
    Biomes towards = Approach(Biomes{}, desert, 1, 0.1f);
    Check(Near(towards.share[static_cast<int>(Biome::Desert)], 0.1f, 1e-5f), "biomes blend over time");
}

Biomes Only(Biome biome)
{
    Biomes biomes;
    biomes.share[0] = 0;
    biomes.share[static_cast<int>(biome)] = 1;
    return biomes;
}

GraphicsOptionsAtmosphereV1 AirOf(Biome biome, Kind kind, float heat = 0, float washed = 0)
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
    Check(fog.cloudCoverage > 0.4f && fog.cloudCoverage < 0.7f && fog.fogDensity > 3 && fog.haze > 1.5f,
        "fog is medium cloud, dense and hazy");
    const auto snow = AirOf(Biome::Snow, Kind::Clear);
    Check(snow.fogColor[0] > 0.8f && snow.fogColor[2] > 0.8f && snow.fogColorWeight > 0.3f && snow.fogDensity > 1.5f,
        "snow fog is white and thick");
    const auto desert = AirOf(Biome::Desert, Kind::Clear);
    Check(desert.fogColor[0] > desert.fogColor[2] + 0.2f && desert.haze > 1.3f, "desert fog is warm and hazy");
    Check(AirOf(Biome::Desert, Kind::Clear, 1).haze > desert.haze, "heat raises the haze");
    const auto city = AirOf(Biome::City, Kind::Clear);
    Check(city.fogColor[0] >= city.fogColor[1] && city.fogColor[1] > city.fogColor[2], "city smog is yellow grey");
    Check(AirOf(Biome::Temperate, Kind::Clear, 0, 1).haze < clear.haze, "rain washes the haze out");
    const auto sand = AirOf(Biome::Desert, Kind::Sandstorm);
    Check(sand.fogColor[0] > sand.fogColor[2] + 0.3f && sand.haze > 3, "sandstorms are orange and thick");

    Biomes half;
    half.share[0] = 0.5f;
    half.share[static_cast<int>(Biome::Snow)] = 0.5f;
    const auto mixed = AtmosphereFor(Combine(half, Kind::Clear, Kind::Clear, 1, true, true), true, 0, 0);
    Check(mixed.fogColorWeight > 0 && mixed.fogColorWeight < snow.fogColorWeight, "biomes blend the fog colour");
    const auto fading = AtmosphereFor(Combine(Only(Biome::Temperate), Kind::Clear, Kind::Overcast, 0.5f, true, true),
        true, 0, 0);
    Check(fading.cloudCoverage > clear.cloudCoverage && fading.cloudCoverage < 0.8f, "weather changes blend clouds");
    const auto held = AtmosphereFor(Combine(Only(Biome::Snow), Kind::Clear, Kind::Clear, 1, false, true), false, 0, 0);
    Check(held.cloudCoverage < 0 && held.fogColorWeight > 0.3f, "without the cycle clouds follow the game's rain");
    const auto stock = AtmosphereFor(Combine(Biomes{}, Kind::Clear, Kind::Clear, 1, false, false), false, 0, 0);
    Check(stock.fogDensity == 1 && stock.fogColorWeight == 0 && stock.haze == 1 && stock.cloudCoverage < 0,
        "vanilla is the stock atmosphere");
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
    Check(Near(out[0], out[1], 1e-5f) && out[2] >= stock[2], "whiten removes the tint without darkening");

    Fog fog[FogSets], scaled[FogSets];
    for (int set = 0; set < FogSets; ++set)
        fog[set] = {{1, 1, 1, 1}, 200, 12000, 0.001f * (set + 1), -1800, 3000};
    ScaleFog(fog, scaled, Look{});
    Check(std::memcmp(fog, scaled, sizeof(fog)) == 0, "neutral look keeps the fog");
    Look thick;
    thick.fogDensity = 100;
    thick.fogDistance = 0.001f;
    ScaleFog(fog, scaled, thick);
    Check(scaled[Day].density <= 0.05f && scaled[Day].end >= 250 && scaled[Day].start <= scaled[Day].end * 0.5f,
        "fog stays in range");
}
}

int main()
{
    Clock();
    Selection();
    Mapping();
    Blending();
    Atmosphere();
    Tables();
    if (!failures)
        std::printf("All checks passed.\n");
    return failures ? 1 : 0;
}
