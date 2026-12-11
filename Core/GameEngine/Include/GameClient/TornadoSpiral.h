#pragma once

#include <cmath>

namespace TornadoSpiral
{
struct State
{
	float position;
	float angle;
};

inline State advance(State state, float logicFrames, float acceleration, float rotationsPerMinute, float diameter)
{
	const float shrunk = state.position - acceleration * logicFrames;
	state.position = shrunk - diameter * std::floor(shrunk / diameter);
	const float phase = 1.0f - state.position / diameter;
	state.angle += rotationsPerMinute * phase * phase * logicFrames;
	return state;
}
}
