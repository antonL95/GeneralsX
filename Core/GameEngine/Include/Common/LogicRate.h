#pragma once

namespace LogicRate
{
inline constexpr int DEFAULT_FRAMES_PER_SECOND = 30;
inline constexpr int RETAIL_FRAMES_PER_SECOND = 5;
inline constexpr int MSECS_PER_SECOND = 1000;
inline constexpr float RETAIL_TRAVEL_FLOOR_PER_STEP = 0.1f;

inline int s_framesPerSecond = DEFAULT_FRAMES_PER_SECOND;
inline float s_framesPerSecondReal = static_cast<float>(DEFAULT_FRAMES_PER_SECOND);
inline float s_secondsPerFrameReal = 1.0f / static_cast<float>(DEFAULT_FRAMES_PER_SECOND);
inline float s_framesPerMsecReal = static_cast<float>(DEFAULT_FRAMES_PER_SECOND) / static_cast<float>(MSECS_PER_SECOND);
inline float s_msecPerFrameReal = static_cast<float>(MSECS_PER_SECOND) / static_cast<float>(DEFAULT_FRAMES_PER_SECOND);

inline int framesPerSecond() { return s_framesPerSecond; }
inline float framesPerSecondReal() { return s_framesPerSecondReal; }
inline float secondsPerFrameReal() { return s_secondsPerFrameReal; }
inline float framesPerMsecReal() { return s_framesPerMsecReal; }
inline float msecPerFrameReal() { return s_msecPerFrameReal; }
inline bool isRetailRate() { return s_framesPerSecond == RETAIL_FRAMES_PER_SECOND; }

inline void setFramesPerSecond(int fps)
{
	if (fps != DEFAULT_FRAMES_PER_SECOND && fps != RETAIL_FRAMES_PER_SECOND)
		return;
	s_framesPerSecond = fps;
	s_framesPerSecondReal = static_cast<float>(fps);
	s_secondsPerFrameReal = 1.0f / s_framesPerSecondReal;
	s_framesPerMsecReal = s_framesPerSecondReal / static_cast<float>(MSECS_PER_SECOND);
	s_msecPerFrameReal = static_cast<float>(MSECS_PER_SECOND) / s_framesPerSecondReal;
}

inline float distanceAfterStep(float distanceToGoal, float speedPerStep)
{
	return distanceToGoal - speedPerStep;
}

inline constexpr unsigned hordeRefreshInterval(int fps)
{
	return fps == RETAIL_FRAMES_PER_SECOND ? 2u : static_cast<unsigned>((fps * 4) / 15);
}

inline constexpr float swoopStrikeRemainingSteps(int fps)
{
	return fps == RETAIL_FRAMES_PER_SECOND ? 2.0f : 1.0f;
}

inline constexpr bool swoopApproachEndsInRange(int fps)
{
	return fps == RETAIL_FRAMES_PER_SECOND;
}

inline constexpr float HORDE_ANCHOR_STOP_SHORT = 15.0f;

inline constexpr float hordeAnchorStopShort(bool plainMoveDestination)
{
	return plainMoveDestination ? HORDE_ANCHOR_STOP_SHORT : 0.0f;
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
	return 1.0f - expNeg(ratePerSec * s_secondsPerFrameReal);
}
}
