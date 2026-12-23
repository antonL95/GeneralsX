#pragma once

namespace ApproachTarget
{
inline bool moved(float driftX, float driftY, float toTargetX, float toTargetY)
{
	constexpr float tolerance = 1.f / (10.f * 10.f);
	return driftX * driftX + driftY * driftY > (toTargetX * toTargetX + toTargetY * toTargetY) * tolerance;
}
}
