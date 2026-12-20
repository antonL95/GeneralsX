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

inline constexpr float REST_CELL_SIZE = 10.0f;
inline constexpr int REST_CELLS_FROM_GOAL = 2;

enum class RestSource : unsigned char { None, Script, Player };

struct RestOffset
{
	float x;
	float y;
};

inline RestOffset largeRectangleRestOffset(RestSource source, float startX, float startY, float goalX, float goalY)
{
	constexpr float reach = REST_CELL_SIZE * static_cast<float>(REST_CELLS_FROM_GOAL);
	if (source == RestSource::Script)
		return { -reach, 0.0f };
	if (source != RestSource::Player)
		return { 0.0f, 0.0f };
	const float dx = startX - goalX;
	const float dy = startY - goalY;
	const float ax = dx < 0.0f ? -dx : dx;
	const float ay = dy < 0.0f ? -dy : dy;
	if (ax == 0.0f && ay == 0.0f)
		return { 0.0f, 0.0f };
	const float distanceSquared = dx * dx + dy * dy;
	int cx = 0;
	int cy = 0;
	while (true)
	{
		const float walkedSquared = static_cast<float>(cx * cx + cy * cy) * (REST_CELL_SIZE * REST_CELL_SIZE);
		if (cx * cx + cy * cy >= REST_CELLS_FROM_GOAL * REST_CELLS_FROM_GOAL || walkedSquared > distanceSquared)
			break;
		const float crossX = static_cast<float>(2 * cx + 1) * ay;
		const float crossY = static_cast<float>(2 * cy + 1) * ax;
		if (crossX < crossY)
			++cx;
		else
			++cy;
	}
	return { (dx < 0.0f ? -1.0f : 1.0f) * static_cast<float>(cx) * REST_CELL_SIZE,
		(dy < 0.0f ? -1.0f : 1.0f) * static_cast<float>(cy) * REST_CELL_SIZE };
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
