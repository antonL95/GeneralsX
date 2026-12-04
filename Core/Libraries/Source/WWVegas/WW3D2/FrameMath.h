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

struct ViewportPixels
{
	unsigned int x = 0;
	unsigned int y = 0;
	unsigned int width = 0;
	unsigned int height = 0;
};

ViewportPixels Camera_Viewport(float minX, float minY, float maxX, float maxY, int targetWidth, int targetHeight);
void Apply_Z_Bias(float projection[16], int zbias, float zNear, float zFar);

FitRect Fit_Rect(int gameWidth, int gameHeight, int targetWidth, int targetHeight);
void Gamma_Ramp(float gamma, float bright, float contrast, bool useLimit, std::uint16_t ramp[3 * GammaRampEntries]);
}
