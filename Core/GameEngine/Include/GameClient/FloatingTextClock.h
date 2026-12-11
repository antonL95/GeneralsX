#pragma once

#include <algorithm>

#include "Common/LogicRate.h"
#include "GameClient/ClientTime.h"

namespace FloatingTextClock
{
struct State
{
	float age = 0.0f;
};

inline void advance(State& state, float elapsedSeconds)
{
	state.age += elapsedSeconds;
}

inline float rise(const State& state, float riseSpeedPerLogicFrame)
{
	return state.age * riseSpeedPerLogicFrame * static_cast<float>(LogicRate::FRAMES_PER_SECOND);
}

inline float alpha(const State& state, float startAlpha, float vanishRatePerLogicFrame, float timeOutSeconds)
{
	const float over = state.age - timeOutSeconds;
	if (over <= 0.0f)
		return startAlpha;
	const float clientFrames = over * static_cast<float>(ClientTime::FRAMES_PER_SECOND);
	const float ratePerClientFrame = vanishRatePerLogicFrame * static_cast<float>(LogicRate::FRAMES_PER_SECOND)
		/ static_cast<float>(ClientTime::FRAMES_PER_SECOND);
	return std::max(0.0f, startAlpha - 0.5f * ratePerClientFrame * clientFrames * clientFrames);
}
}
