#pragma once

namespace RenderPosition
{
inline void translation(const float transform[12], float out[3])
{
	out[0] = transform[3];
	out[1] = transform[7];
	out[2] = transform[11];
}
}
