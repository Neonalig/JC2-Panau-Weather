#pragma once

#include <cstdint>
#include <random>

namespace weather {

/// <summary>One rain or snow particle, as the game's precipitation object stores it.</summary>
/// <remarks>Position in world metres, a spin value, type 0 for rain and 1 for snow, and two sprite indices.</remarks>
struct Particle
{
    float x, y, z, spin;
    std::uint16_t type;
    std::uint8_t snowSprite, rainSprite;
};
static_assert(sizeof(Particle) == 20);

/// <summary>Moves particles [from, to) to random points in the box of half size half around centre.</summary>
/// <remarks>The game spawns particles on the surface of a sphere and moves every particle of a type at one speed, so
/// fresh particles keep a hollow shell that sweeps past the camera in waves. Spread particles fill the box evenly, and
/// the box wrap keeps them even.</remarks>
inline void Spread(Particle* particles, unsigned from, unsigned to, const float (&centre)[3], float half,
                   std::mt19937& random)
{
    std::uniform_real_distribution<float> offset(-half, half);
    for (unsigned i = from; i < to; ++i)
    {
        particles[i].x = centre[0] + offset(random);
        particles[i].y = centre[1] + offset(random);
        particles[i].z = centre[2] + offset(random);
    }
}
}
