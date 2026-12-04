#pragma once

#include <cstdint>

namespace Render
{
constexpr int GammaRampEntries = 256;

struct FitRect
{
	int x = 0;
	int y = 0;
	int width = 0;
	int height = 0;
};

FitRect Fit_Rect(int gameWidth, int gameHeight, int targetWidth, int targetHeight);
void Gamma_Ramp(float gamma, float bright, float contrast, bool useLimit, std::uint16_t ramp[3 * GammaRampEntries]);
}
