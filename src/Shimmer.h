#pragma once

#include <Windows.h>

namespace shimmer {
using LogLine = void (*)(const char* message);

/// <summary>Heat shimmer for the next frames.</summary>
/// <remarks>pixels is the largest offset in pixels at 1080 lines, 0 for none. Written by the game thread, read on the
/// render thread.</remarks>
void SetStrength(float pixels) noexcept;

/// <summary>Registers the heat shimmer pass before the HUD.</summary>
/// <remarks>image is the JC2 module base. The pass reads the game's linear depth copy and camera and offsets distant pixels
/// with a rising wave. Returns false when Asset Composition cannot take the callback.</remarks>
bool Install(BYTE* image, LogLine log);
}
