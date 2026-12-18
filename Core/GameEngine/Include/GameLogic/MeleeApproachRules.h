#pragma once

namespace MeleeApproachRules
{
inline bool shouldHandOver(float distanceSquared, float threshold)
{
	return threshold > 0.0f && distanceSquared < threshold * threshold;
}
}
