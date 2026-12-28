#pragma once

namespace AuraRange
{
inline constexpr float kSearchMargin = 1.0f;

inline bool reaches(float range, float distanceSquared)
{
	return range > 0.0f && distanceSquared <= range * range;
}
}
