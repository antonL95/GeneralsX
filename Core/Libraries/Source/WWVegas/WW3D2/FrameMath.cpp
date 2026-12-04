#include "FrameMath.h"

#include <algorithm>
#include <cmath>

namespace Render
{
ViewportPixels Camera_Viewport(float minX, float minY, float maxX, float maxY, int targetWidth, int targetHeight)
{
	ViewportPixels viewport;
	viewport.x = (unsigned int)(minX * (float)targetWidth);
	viewport.y = (unsigned int)(minY * (float)targetHeight);
	viewport.width = (unsigned int)((maxX - minX) * (float)targetWidth);
	viewport.height = (unsigned int)((maxY - minY) * (float)targetHeight);
	return viewport;
}

void Apply_Z_Bias(float projection[16], int zbias, float zNear, float zFar)
{
	float scaledBias = zbias;
	scaledBias *= (1.0f / 16.0f);
	scaledBias *= 1.0f / (zFar - zNear);
	projection[2 * 4 + 2] -= scaledBias * projection[3 * 4 + 2];
}

FitRect Fit_Rect(int gameWidth, int gameHeight, int targetWidth, int targetHeight)
{
	FitRect rect;
	const float gameAspect = (float)gameWidth / (float)gameHeight;
	const float targetAspect = (float)targetWidth / (float)targetHeight;
	if (targetAspect > gameAspect)
	{
		rect.width = (int)(targetHeight * gameAspect);
		rect.height = targetHeight;
		rect.x = (targetWidth - rect.width) / 2;
		rect.y = 0;
	}
	else
	{
		rect.width = targetWidth;
		rect.height = (int)(targetWidth / gameAspect);
		rect.x = 0;
		rect.y = (targetHeight - rect.height) / 2;
	}
	return rect;
}

void Gamma_Ramp(float gamma, float bright, float contrast, bool useLimit, std::uint16_t ramp[3 * GammaRampEntries])
{
	gamma = std::clamp(gamma, 0.6f, 6.0f);
	bright = std::clamp(bright, -0.5f, 0.5f);
	contrast = std::clamp(contrast, 0.5f, 2.0f);
	const float inverseGamma = 1.0f / gamma;
	const float limit = useLimit ? (contrast - 1) / 2 * contrast : 0.0f;
	for (int i = 0; i < GammaRampEntries; ++i)
	{
		const float in = i / 256.0f;
		float x = std::clamp(in - limit, 0.0f, 1.0f);
		x = powf(x, inverseGamma);
		const float out = std::clamp(contrast * x + bright, 0.0f, 1.0f);
		const std::uint16_t value = (std::uint16_t)(out * 65535);
		ramp[i] = value;
		ramp[GammaRampEntries + i] = value;
		ramp[GammaRampEntries * 2 + i] = value;
	}
}
}
