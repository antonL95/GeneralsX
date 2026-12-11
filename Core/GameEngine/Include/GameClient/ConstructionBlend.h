#pragma once

namespace ConstructionBlend
{
struct State
{
	float from = 0.0f;
	float to = 0.0f;
	unsigned frame = 0;
	bool valid = false;
};

inline float advance(State& state, float logicPercent, unsigned logicFrame, float phase)
{
	if (!state.valid)
	{
		state.from = logicPercent;
		state.to = logicPercent;
		state.frame = logicFrame;
		state.valid = true;
	}
	else if (logicFrame != state.frame)
	{
		state.from = state.to;
		state.to = logicPercent;
		state.frame = logicFrame;
	}
	else
	{
		state.to = logicPercent;
	}
	const float clamped = phase < 0.0f ? 0.0f : (phase > 1.0f ? 1.0f : phase);
	return state.from + (state.to - state.from) * clamped;
}
}
