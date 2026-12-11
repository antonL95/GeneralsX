#pragma once

namespace LogicRate
{
inline constexpr int FRAMES_PER_SECOND = 5;
inline constexpr int MSECS_PER_SECOND = 1000;
inline constexpr float RETAIL_TRAVEL_FLOOR_PER_STEP = 0.1f;
inline constexpr float FRAMES_PER_SECOND_REAL = static_cast<float>(FRAMES_PER_SECOND);
inline constexpr float SECONDS_PER_FRAME_REAL = 1.0f / FRAMES_PER_SECOND_REAL;
inline constexpr float FRAMES_PER_MSEC_REAL = FRAMES_PER_SECOND_REAL / static_cast<float>(MSECS_PER_SECOND);
inline constexpr float MSEC_PER_FRAME_REAL = static_cast<float>(MSECS_PER_SECOND) / FRAMES_PER_SECOND_REAL;
inline constexpr unsigned HORDE_REFRESH_STEPS = 2u;
inline constexpr float SWOOP_STRIKE_REMAINING_STEPS = 2.0f;

inline constexpr bool matchesBuild(int rate)
{
	return rate == FRAMES_PER_SECOND;
}

inline float distanceAfterStep(float distanceToGoal, float speedPerStep)
{
	return distanceToGoal - speedPerStep;
}

inline constexpr float HORDE_ANCHOR_STOP_SHORT = 15.0f;

inline constexpr float hordeAnchorStopShort(bool plainMoveDestination)
{
	return plainMoveDestination ? HORDE_ANCHOR_STOP_SHORT : 0.0f;
}

inline constexpr bool hordeAnchorHasStoppedShort(bool plainMoveDestination, float distanceToGoal, float closeEnough, float speed)
{
	return plainMoveDestination && distanceToGoal <= HORDE_ANCHOR_STOP_SHORT + closeEnough && speed <= 0.0f;
}

inline float hordeAnchorBrakeSpeed(float distanceToStop, float braking)
{
	if (distanceToStop <= 0.0f || braking <= 0.0f)
		return 0.0f;
	float level = 0.0f;
	while (braking * ((level + 1.0f) * (level + 2.0f) * 0.5f + (level + 1.0f)) <= distanceToStop)
		level += 1.0f;
	return level > 0.0f ? level * braking : (distanceToStop < braking ? distanceToStop : braking);
}

inline float pow6(float base)
{
	const float sq = base * base;
	const float cube = sq * base;
	return cube * cube;
}

inline float expNeg(float x)
{
	if (x <= 0.0f)
		return 1.0f;
	if (x >= 80.0f)
		return 0.0f;
	const int k = static_cast<int>(x * 1.4426950408889634f + 0.5f);
	const float r = x - static_cast<float>(k) * 0.6931471805599453f;
	float poly = 1.0f - r * (1.0f - r * (0.5f - r * (0.16666667f - r * (0.041666668f - r * (0.008333334f - r * 0.0013888889f)))));
	for (int i = 0; i < k; ++i)
		poly *= 0.5f;
	return poly;
}

inline float expDecayFactor(float ratePerSec)
{
	return 1.0f - expNeg(ratePerSec * SECONDS_PER_FRAME_REAL);
}
}
