#pragma once

#include <algorithm>
#include <cmath>
#include <iterator>

namespace weather {

/// <summary>Surroundings that set the weather odds and the lighting.</summary>
enum class Biome { Temperate, Jungle, Desert, Snow, City, Count };

/// <summary>Weather types the cycle picks from.</summary>
enum class Kind { Clear, Cloudy, Overcast, Rain, Thunderstorm, Fog, Snowfall, Blizzard, Sandstorm, Count };

constexpr int kBiomes = static_cast<int>(Biome::Count);
constexpr int kKinds = static_cast<int>(Kind::Count);

inline const char* BiomeName(Biome biome)
{
    constexpr const char* names[]{"Temperate", "Jungle", "Desert", "Snow", "City"};
    return names[static_cast<int>(biome)];
}

inline const char* KindName(Kind kind)
{
    constexpr const char* names[]{"Clear", "Cloudy", "Overcast", "Rain", "Thunderstorm", "Fog", "Snowfall", "Blizzard",
                                  "Sandstorm"};
    return names[static_cast<int>(kind)];
}

struct Color
{
    float r{1}, g{1}, b{1};
};

inline Color Lerp(Color a, Color b, float t)
{
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

inline Color operator*(Color a, Color b)
{
    return {a.r * b.r, a.g * b.g, a.b * b.b};
}

/// <summary>What one weather or biome does to the Graphics Options atmosphere.</summary>
/// <remarks>clouds is the volumetric cloud coverage, 0 to 1. haze multiplies the sky haze. fog is the linear height fog
/// colour, applied by fogWeight, 0 to 1. wind is the wind speed at 10 m in m/s, which sets the sea state.</remarks>
struct Air
{
    float clouds{0.5f}, haze{1};
    Color fog{};
    float fogWeight{};
    float wind{4};
};

/// <summary>Returns the atmosphere of a weather type.</summary>
inline Air KindAir(Kind kind)
{
    switch (kind)
    {
    case Kind::Cloudy: return {0.45f, 1.0f, {}, 0, 6};
    case Kind::Overcast: return {0.8f, 1.2f, {0.52f, 0.55f, 0.58f}, 0.45f, 8};
    case Kind::Rain: return {0.9f, 0.9f, {0.45f, 0.48f, 0.52f}, 0.6f, 9};
    case Kind::Thunderstorm: return {1.0f, 0.9f, {0.35f, 0.37f, 0.42f}, 0.7f, 16};
    case Kind::Fog: return {0.55f, 2.5f, {0.8f, 0.81f, 0.82f}, 1.0f, 2};
    case Kind::Snowfall: return {0.85f, 1.3f, {0.82f, 0.85f, 0.9f}, 0.6f, 8};
    case Kind::Blizzard: return {1.0f, 2.0f, {0.88f, 0.9f, 0.94f}, 0.8f, 18};
    case Kind::Sandstorm: return {0.05f, 1.6f, {0.8f, 0.75f, 0.66f}, 0.8f, 14};
    default: return {0.2f, 1.0f, {}, 0, 4};
    }
}

/// <summary>Returns the atmosphere a biome adds in any weather.</summary>
/// <remarks>clouds and wind are unused.</remarks>
inline Air BiomeAir(Biome biome)
{
    switch (biome)
    {
    case Biome::Jungle: return {0.5f, 1.2f, {0.62f, 0.7f, 0.64f}, 0.3f};
    case Biome::Desert: return {0.5f, 1.5f, {0.84f, 0.74f, 0.6f}, 0.4f};
    case Biome::Snow: return {0.5f, 1.1f, {0.88f, 0.91f, 0.95f}, 0.5f};
    case Biome::City: return {0.5f, 1.3f, {0.62f, 0.6f, 0.5f}, 0.4f};
    default: return {};
    }
}

/// <summary>Blends two atmospheres. Fog colours blend by their weights.</summary>
inline Air Mix(const Air& a, const Air& b, float t)
{
    Air out{a.clouds + (b.clouds - a.clouds) * t, a.haze + (b.haze - a.haze) * t, {}, 0, a.wind + (b.wind - a.wind) * t};
    const float wa = a.fogWeight * (1 - t), wb = b.fogWeight * t;
    out.fogWeight = wa + wb;
    if (out.fogWeight > 1e-5f)
        out.fog = {(a.fog.r * wa + b.fog.r * wb) / out.fogWeight, (a.fog.g * wa + b.fog.g * wb) / out.fogWeight,
                   (a.fog.b * wa + b.fog.b * wb) / out.fogWeight};
    return out;
}

/// <summary>What one weather or biome does to the sky, precipitation, fog and light.</summary>
/// <remarks>
/// cover is the game's cloud amount, 1 for the stock sky. rain is the precipitation intensity, 0 to 1, and snow the
/// share of it falling as snow. gloom moves clear-sky colours and fog towards the game's rain set, 0 to 1. fogDensity
/// and fogDistance multiply the game's fog density and fog distance. light multiplies the sun light. ground moves the
/// game's fog layer down to the camera, 0 to 1. box is the half size in metres of the volume around the camera that
/// holds the precipitation particles, 3 in stock, so a smaller box packs them closer. wind is the sideways drift of
/// the particles in metres per second and fall multiplies their stock fall speed. tint multiplies fog and cloud
/// colours. whiten moves them towards the veil colour at their own brightness, 0 to 1. snowSky moves clear-sky
/// colours and fog towards the game's snow set, 0 to 1. veil is the hue whiten moves towards, white by default. dust
/// turns the snow particles into blowing sand, 0 to 1: sand colour and no lightning. air is the Graphics Options
/// atmosphere.
/// </remarks>
struct Look
{
    float cover{1}, rain{}, snow{}, gloom{}, fogDensity{1}, fogDistance{1}, light{1};
    float ground{}, box{3}, wind{3}, fall{1};
    Color tint{};
    float whiten{}, snowSky{};
    Color veil{};
    float dust{};
    Air air{};
};

/// <summary>Returns the look of a weather type.</summary>
/// <remarks>Rain at 0.9 or above lets the game draw lightning. The game greys the sky and fog by the rain itself, so
/// gloom stays low in rain and snow. The game colours fog with the sky colours, so fog and dust take their hue from
/// the veil.</remarks>
inline Look KindLook(Kind kind)
{
    switch (kind)
    {
    case Kind::Cloudy: return {0.95f, 0, 0, 0.1f, 1, 1, 0.95f, 0, 3, 3, 1};
    case Kind::Overcast: return {1.3f, 0, 0, 0.65f, 1.6f, 0.65f, 0.8f, 0.1f, 3, 3, 1, {}, 0.5f};
    case Kind::Rain: return {1.45f, 0.85f, 0, 0.3f, 1.8f, 0.5f, 0.8f, 0.25f, 2.0f, 3.5f, 1.2f};
    case Kind::Thunderstorm: return {1.7f, 1.0f, 0, 0.35f, 2.2f, 0.4f, 0.7f, 0.35f, 1.6f, 7.0f, 1.4f};
    case Kind::Fog: return {0.9f, 0, 0, 0.3f, 4.0f, 0.05f, 0.9f, 1.0f, 3, 3, 1, {}, 0.85f};
    case Kind::Snowfall: return {1.4f, 1.0f, 1, 0.2f, 2.5f, 0.4f, 0.85f, 0.35f, 2.0f, 2.0f, 1.6f, {}, 0.5f};
    case Kind::Blizzard: return {1.7f, 1.0f, 1, 0.3f, 3.5f, 0.12f, 0.75f, 0.8f, 2.0f, 9.0f, 3.5f, {}, 0.7f};
    case Kind::Sandstorm:
        return {0.7f, 0.85f, 1, 0.1f, 2.0f, 0.1f, 0.8f, 0.6f, 1.5f, 12.0f, 0.2f, {1.0f, 0.93f, 0.82f}, 0.85f, 0,
                {0.95f, 0.82f, 0.64f}, 1.0f};
    default: return {0.6f, 0, 0, 0, 1, 1, 1};
    }
}

/// <summary>Returns the lighting a biome adds in any weather.</summary>
/// <remarks>Snow thickens the fog and whitens the distance. Desert warms and hazes it. Jungle and city add a light
/// humid or smoggy haze.</remarks>
inline Look BiomeLook(Biome biome)
{
    switch (biome)
    {
    case Biome::Jungle: return {1, 0, 0, 0, 1.35f, 0.85f, 1, 0, 3, 3, 1, {0.93f, 1.0f, 0.96f}};
    case Biome::Desert: return {1, 0, 0, 0, 1.5f, 0.8f, 1, 0, 3, 3, 1, {1.1f, 0.97f, 0.8f}};
    case Biome::Snow: return {1, 0, 0, 0, 2.2f, 0.55f, 1, 0, 3, 3, 1, {}, 0.5f, 0.6f};
    case Biome::City: return {1, 0, 0, 0, 1.3f, 0.85f, 1, 0, 3, 3, 1, {1.04f, 1.0f, 0.92f}};
    default: return {};
    }
}

/// <summary>Returns how much of a biome's fog, haze, tint and fog colour a weather type lets through, 0 to 1.</summary>
/// <remarks>Clear and Cloudy keep the stock distance, so a bright day stays crisp in every biome. The city keeps a
/// faint smog colour in any weather, see CitySmog.</remarks>
inline float KindMurk(Kind kind)
{
    switch (kind)
    {
    case Kind::Clear:
    case Kind::Cloudy: return 0;
    case Kind::Overcast: return 0.6f;
    default: return 1;
    }
}

/// <summary>Least share of the city's fog colour weight shown in any weather.</summary>
constexpr float CitySmog = 0.3f;

/// <summary>Returns a biome look with its fog, tint and whitening scaled towards neutral by murk.</summary>
inline Look Murky(const Look& place, float murk)
{
    Look out = place;
    out.fogDensity = 1 + (place.fogDensity - 1) * murk;
    out.fogDistance = 1 + (place.fogDistance - 1) * murk;
    out.tint = Lerp(Color{}, place.tint, murk);
    out.whiten = place.whiten * murk;
    return out;
}

/// <summary>Returns a biome atmosphere with its haze and fog colour weight scaled towards neutral by murk.</summary>
inline Air Murky(const Air& local, Biome biome, float murk)
{
    Air out = local;
    out.haze = 1 + (local.haze - 1) * murk;
    out.fogWeight = local.fogWeight * (biome == Biome::City ? std::max(murk, CitySmog) : murk);
    return out;
}

/// <summary>Returns the weather type that stands in for a kind inside a biome.</summary>
/// <remarks>Rain falls as snow in the snow biome, storms there are blizzards, and storms in the desert are
/// sandstorms.</remarks>
inline Kind LocalKind(Kind kind, Biome biome)
{
    if (biome == Biome::Snow)
    {
        switch (kind)
        {
        case Kind::Rain: return Kind::Snowfall;
        case Kind::Thunderstorm: return Kind::Blizzard;
        case Kind::Sandstorm: return Kind::Overcast;
        default: return kind;
        }
    }
    if (biome == Biome::Desert)
    {
        switch (kind)
        {
        case Kind::Thunderstorm:
        case Kind::Blizzard: return Kind::Sandstorm;
        case Kind::Snowfall: return Kind::Overcast;
        default: return kind;
        }
    }
    switch (kind)
    {
    case Kind::Snowfall: return Kind::Rain;
    case Kind::Blizzard: return Kind::Thunderstorm;
    case Kind::Sandstorm: return Kind::Overcast;
    default: return kind;
    }
}

/// <summary>Relative odds of each weather type in a biome, in Kind order.</summary>
inline const float* KindOdds(Biome biome)
{
    static constexpr float odds[kBiomes][kKinds]{
        {32, 24, 14, 14, 6, 10, 0, 0, 0},
        {24, 22, 12, 22, 12, 8, 0, 0, 0},
        {44, 22, 8, 3, 0, 4, 0, 0, 19},
        {20, 18, 12, 0, 0, 8, 30, 12, 0},
        {32, 26, 16, 14, 6, 6, 0, 0, 0},
    };
    return odds[static_cast<int>(biome)];
}

/// <summary>True for weather types that Bad Weather scales.</summary>
inline bool IsBad(Kind kind)
{
    return kind != Kind::Clear && kind != Kind::Cloudy;
}

/// <summary>Picks the next weather type.</summary>
/// <param name="badWeather">Multiplier on the odds of every type but Clear and Cloudy.</param>
/// <param name="hour">Hour of day. Fog is likelier from 04:00 to 09:00 and rarer in the afternoon.</param>
/// <param name="previous">Current type, made half as likely so the weather varies.</param>
/// <param name="roll">Uniform random number from 0 to 1.</param>
inline Kind PickKind(Biome biome, float badWeather, float hour, Kind previous, float roll)
{
    const float* odds = KindOdds(biome);
    float weights[kKinds]{}, total{};
    for (int i = 0; i < kKinds; ++i)
    {
        const auto kind = static_cast<Kind>(i);
        float weight = odds[i] * (IsBad(kind) ? badWeather : 1.0f);
        if (kind == Kind::Fog)
            weight *= hour >= 4 && hour < 9 ? 3.0f : hour >= 12 && hour < 18 ? 0.4f : 1.0f;
        if (kind == previous)
            weight *= 0.5f;
        weights[i] = weight;
        total += weight;
    }
    float pick = std::clamp(roll, 0.0f, 0.999999f) * total;
    for (int i = 0; i < kKinds; ++i)
    {
        if (pick < weights[i])
            return static_cast<Kind>(i);
        pick -= weights[i];
    }
    return Kind::Clear;
}

/// <summary>Share of each biome around the camera. Shares sum to 1.</summary>
struct Biomes
{
    float share[kBiomes]{1};

    Biome Dominant() const
    {
        return static_cast<Biome>(std::max_element(std::begin(share), std::end(share)) - std::begin(share));
    }
};

/// <summary>Moves biome shares towards a target at a rate in shares per second.</summary>
inline Biomes Approach(const Biomes& current, const Biomes& target, float seconds, float rate)
{
    Biomes next;
    const float step = std::clamp(seconds * rate, 0.0f, 1.0f);
    for (int i = 0; i < kBiomes; ++i)
        next.share[i] = current.share[i] + (target.share[i] - current.share[i]) * step;
    return next;
}

/// <summary>Combined look of a weather blend across the biomes around the camera.</summary>
/// <param name="from">Weather fading out.</param>
/// <param name="to">Weather fading in.</param>
/// <param name="progress">Transition progress, 0 to 1.</param>
/// <param name="weather">False leaves the weather neutral, for the stock cycle or a scripted hold.</param>
/// <param name="biomeLighting">False leaves the biome lighting neutral.</param>
/// <param name="exact">True keeps each weather type in every biome instead of its local stand-in.</param>
inline Look Combine(const Biomes& biomes, Kind from, Kind to, float progress, bool weather, bool biomeLighting,
                    bool exact = false)
{
    const float t = std::clamp(progress, 0.0f, 1.0f);
    const float smooth = t * t * (3 - 2 * t);
    const auto here = [exact](Kind kind, Biome biome) { return exact ? kind : LocalKind(kind, biome); };
    Look out{0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, {0, 0, 0}};
    out.air = {0, 0, {0, 0, 0}, 0, 0};
    float snowRain{};
    Color veil{0, 0, 0};
    for (int i = 0; i < kBiomes; ++i)
    {
        const float w = biomes.share[i];
        if (w <= 0)
            continue;
        const auto biome = static_cast<Biome>(i);
        Look a = weather ? KindLook(here(from, biome)) : Look{};
        const Look b = weather ? KindLook(here(to, biome)) : Look{};
        a.cover += (b.cover - a.cover) * smooth;
        a.rain += (b.rain - a.rain) * smooth;
        a.snow += (b.snow - a.snow) * smooth;
        a.gloom += (b.gloom - a.gloom) * smooth;
        a.fogDensity += (b.fogDensity - a.fogDensity) * smooth;
        a.fogDistance += (b.fogDistance - a.fogDistance) * smooth;
        a.light += (b.light - a.light) * smooth;
        a.ground += (b.ground - a.ground) * smooth;
        a.box += (b.box - a.box) * smooth;
        a.wind += (b.wind - a.wind) * smooth;
        a.fall += (b.fall - a.fall) * smooth;
        a.tint = Lerp(a.tint, b.tint, smooth);
        a.veil = Lerp(a.veil, b.veil, a.whiten + b.whiten > 1e-5f ? b.whiten * smooth /
            (a.whiten * (1 - smooth) + b.whiten * smooth + 1e-6f) : smooth);
        a.whiten += (b.whiten - a.whiten) * smooth;
        a.dust += (b.dust - a.dust) * smooth;
        const float murk = KindMurk(here(from, biome)) +
            (KindMurk(here(to, biome)) - KindMurk(here(from, biome))) * smooth;
        const Look place = biomeLighting ? Murky(BiomeLook(biome), murk) : Look{};
        out.cover += w * a.cover;
        out.rain += w * a.rain;
        snowRain += w * a.rain * a.snow;
        out.gloom += w * a.gloom;
        out.fogDensity += w * a.fogDensity * place.fogDensity;
        out.fogDistance += w * a.fogDistance * place.fogDistance;
        out.light += w * a.light;
        out.ground += w * a.ground;
        out.box += w * a.box;
        out.wind += w * a.wind;
        out.fall += w * a.fall;
        const Color tint = a.tint * place.tint;
        out.tint = {out.tint.r + w * tint.r, out.tint.g + w * tint.g, out.tint.b + w * tint.b};
        const bool weatherVeil = a.whiten >= place.whiten;
        const float whiten = weatherVeil ? a.whiten : place.whiten;
        const Color hue = weatherVeil ? a.veil : place.veil;
        out.whiten += w * whiten;
        out.dust += w * a.dust;
        veil = {veil.r + w * whiten * hue.r, veil.g + w * whiten * hue.g, veil.b + w * whiten * hue.b};
        out.snowSky += w * place.snowSky;
        // Weather fog colour lies over the biome's.
        const Air air = weather ? Mix(KindAir(here(from, biome)), KindAir(here(to, biome)), smooth) : Air{};
        const Air local = biomeLighting ? Murky(BiomeAir(biome), biome, murk) : Air{};
        const float under = local.fogWeight * (1 - air.fogWeight), weight = air.fogWeight + under;
        out.air.clouds += w * air.clouds;
        out.air.haze += w * air.haze * local.haze;
        out.air.wind += w * air.wind;
        out.air.fogWeight += w * weight;
        out.air.fog = {out.air.fog.r + w * (air.fog.r * air.fogWeight + local.fog.r * under),
                       out.air.fog.g + w * (air.fog.g * air.fogWeight + local.fog.g * under),
                       out.air.fog.b + w * (air.fog.b * air.fogWeight + local.fog.b * under)};
    }
    // out.air.fog holds weighted sums until here.
    const float fogWeight = out.air.fogWeight;
    out.air.fog = fogWeight > 1e-5f ? Color{out.air.fog.r / fogWeight, out.air.fog.g / fogWeight,
                                            out.air.fog.b / fogWeight} : Color{};
    out.snow = out.rain > 1e-4f ? std::clamp(snowRain / out.rain, 0.0f, 1.0f) : 0.0f;
    out.veil = out.whiten > 1e-5f ? Color{veil.r / out.whiten, veil.g / out.whiten, veil.b / out.whiten} : Color{};
    return out;
}

/// <summary>Returns a look part way through a weather change.</summary>
/// <param name="progress">Change progress, 0 to 1.</param>
/// <remarks>Clouds, fog and light change over the first 60% and precipitation over the last 60% when precipitation
/// grows, and the other way round when it eases, so clouds build before rain and rain stops before they clear.
/// Snow share and sand follow whichever side has precipitation, so the first and last particles are the right
/// kind.</remarks>
inline Look Blend(const Look& from, const Look& to, float progress)
{
    const auto phase = [](float t) {
        const float x = std::clamp(t / 0.6f, 0.0f, 1.0f);
        return x * x * (3 - 2 * x);
    };
    const float t = std::clamp(progress, 0.0f, 1.0f);
    const bool growing = to.rain >= from.rain;
    const float sky = growing ? phase(t) : phase(t - 0.4f);
    const float fall = growing ? phase(t - 0.4f) : phase(t);
    const auto mix = [](float a, float b, float s) { return a + (b - a) * s; };
    const auto carried = [&](float a, float b) {
        return from.rain < 1e-4f ? b : to.rain < 1e-4f ? a : mix(a, b, fall);
    };
    Look out;
    out.cover = mix(from.cover, to.cover, sky);
    out.rain = mix(from.rain, to.rain, fall);
    out.snow = carried(from.snow, to.snow);
    out.dust = carried(from.dust, to.dust);
    out.gloom = mix(from.gloom, to.gloom, sky);
    out.fogDensity = mix(from.fogDensity, to.fogDensity, sky);
    out.fogDistance = mix(from.fogDistance, to.fogDistance, sky);
    out.light = mix(from.light, to.light, sky);
    out.ground = mix(from.ground, to.ground, sky);
    out.box = mix(from.box, to.box, fall);
    out.wind = mix(from.wind, to.wind, fall);
    out.fall = mix(from.fall, to.fall, fall);
    out.tint = Lerp(from.tint, to.tint, sky);
    // The veil hue moves by the share of whitening each side brings, so a side without one keeps the other's hue.
    out.veil = Lerp(from.veil, to.veil, from.whiten + to.whiten > 1e-5f ? to.whiten * sky /
        (from.whiten * (1 - sky) + to.whiten * sky + 1e-6f) : sky);
    out.whiten = mix(from.whiten, to.whiten, sky);
    out.snowSky = mix(from.snowSky, to.snowSky, sky);
    out.air = Mix(from.air, to.air, sky);
    return out;
}

/// <summary>Fade of the written look from the look shown when a change began to the current target.</summary>
/// <remarks>The target is passed each frame, so biome blending carries on during a change and a new change can begin
/// part way through another.</remarks>
struct Transition
{
    Look start{};
    float seconds{}, progress{1};

    /// <param name="duration">Real seconds. 0 switches at once.</param>
    void Begin(const Look& shown, float duration)
    {
        start = shown;
        seconds = std::max(0.0f, duration);
        progress = seconds > 0 ? 0.0f : 1.0f;
    }

    void Advance(float dt)
    {
        if (progress < 1)
            progress = std::min(1.0f, progress + dt / seconds);
    }

    Look Apply(const Look& target) const
    {
        return progress >= 1 ? target : Blend(start, target, progress);
    }
};

/// <summary>Returns the length of a weather change in real seconds.</summary>
/// <param name="setting">Weather Transition, in seconds.</param>
/// <param name="instant">True for the Test Tour and its restore, which need the change done at once.</param>
inline float TransitionSeconds(float setting, bool instant)
{
    return instant ? 0.0f : std::max(0.0f, setting);
}

/// <summary>Stock precipitation colour (0xA5402A): red, green and blue multipliers of the scene light.</summary>
constexpr Color kStockDrops{0.654f, 0.572f, 0.921f};
/// <summary>Precipitation colour of blowing sand.</summary>
constexpr Color kDustDrops{0.8f, 0.56f, 0.3f};
/// <summary>Brightest channel blowing sand is drawn with, after the scene light.</summary>
constexpr float kDustPeak = 0.75f;
/// <summary>Precipitation colour of snowflakes.</summary>
constexpr Color kSnowDrops{0.92f, 0.94f, 0.98f};

/// <summary>Returns the colour the game draws rain and snow particles with for a look.</summary>
/// <param name="light">The weather light value (weather +0x83C). The game multiplies the colour by four times it.</param>
/// <remarks>The game draws rain and snow in one colour. Snow takes over from a snow share of 0.5 to 0.8. Sand is
/// scaled down in bright light so its brightest channel stays at kDustPeak and keeps its hue.</remarks>
inline Color DropColor(const Look& look, float light = 0.25f)
{
    const float snow = std::clamp((look.snow - 0.5f) / 0.3f, 0.0f, 1.0f) * (look.rain > 0 ? 1.0f : 0.0f);
    const float dust = std::clamp(look.dust, 0.0f, 1.0f);
    const Color color = Lerp(Lerp(kStockDrops, kSnowDrops, snow), kDustDrops, dust);
    const float peak = std::max({color.r, color.g, color.b}) * std::max(0.0f, light) * 4.0f;
    const float scale = peak > kDustPeak ? kDustPeak / peak : 1.0f;
    return Lerp(color, color * Color{scale, scale, scale}, dust);
}

/// <summary>Returns the precipitation storm value, which lets the game draw lightning.</summary>
inline float StormFor(const Look& look)
{
    return std::max(0.0f, look.rain * 1.5f - 1.0f) * (1.0f - std::clamp(look.dust, 0.0f, 1.0f));
}

/// <summary>Game hours per real second in each band of the stock clock, at time scale 1.</summary>
/// <remarks>
/// The stock tick (0x8A6B90) runs 21:00-03:00 at night, 03:00-06:00 and 18:00-21:00 at twilight, 06:00-07:00 and
/// 17:00-18:00 at golden, 10:30-13:30 at noon and the rest of the day at day speed. A stock day takes 41.6 minutes
/// from 06:00 to 18:00 and a night 8 minutes.
/// </remarks>
struct ClockRates
{
    float night{0.0208333f}, twilight{0.03125f}, golden{0.0052083f}, day{0.0104167f}, noon{0.0020833f};
};

/// <summary>Returns the clock band rate for an hour, matching the stock tick's comparisons.</summary>
inline float BandRate(const ClockRates& rates, float hour)
{
    if (hour < 3 || hour > 21)
        return rates.night;
    if (hour < 6 || hour > 18)
        return rates.twilight;
    if (hour < 7 || hour > 17)
        return rates.golden;
    if (hour > 10.5f && hour < 13.5f)
        return rates.noon;
    return rates.day;
}

/// <summary>Returns clock rates for a day (06:00-18:00) and a night (18:00-06:00) length in real minutes.</summary>
/// <remarks>0 keeps the stock rates for that half. Golden hours run at two thirds speed so dawn and dusk
/// linger.</remarks>
inline ClockRates RatesFor(int dayMinutes, int nightMinutes)
{
    ClockRates rates;
    if (dayMinutes > 0)
    {
        // Twelve day hours: two golden hours at 1.5 units each and ten at 1 unit.
        const float unit = dayMinutes * 60.0f / 13.0f;
        rates.golden = 1.0f / (1.5f * unit);
        rates.day = rates.noon = 1.0f / unit;
    }
    if (nightMinutes > 0)
        rates.night = rates.twilight = 12.0f / (nightMinutes * 60.0f);
    return rates;
}

/// <summary>Real seconds a clock takes to run from one hour to another, stepping in minutes.</summary>
inline float SecondsBetween(const ClockRates& rates, float from, float to)
{
    float seconds{};
    for (float hour = from; hour < to; hour += 1.0f / 60.0f)
        seconds += (1.0f / 60.0f) / BandRate(rates, hour + 1.0f / 120.0f);
    return seconds;
}
}
