#include "../src/Plugin.cpp"

int main()
{
    ini = L".\\missing.ini";
    ReadOptions();
    const bool defaults = options.weather && options.lighting && options.badWeather == 1.0f &&
        options.weatherMinutes == 10.0f && options.dayMinutes == 30 && options.nightMinutes == 15 &&
        options.shimmer == 1.5f && options.customClock;
    const bool sites = patches[ClockSite].va == ClockTickSite && patches[EnvironmentSiteIndex].va == EnvironmentSite;
    return defaults && sites ? 0 : 1;
}
