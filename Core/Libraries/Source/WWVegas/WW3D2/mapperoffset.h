#pragma once

#include <cmath>

namespace MapperOffset
{
inline float linear(float current, float perMs, unsigned int deltaMs, bool clampFix, float scale)
{
	const float offset = current + perMs * static_cast<float>(deltaMs);
	if (!clampFix)
		return offset - std::floor(offset);
	if (offset < -scale)
		return -scale;
	if (offset > scale)
		return scale;
	return offset;
}
}
