#pragma once

#include "Common/LogicRate.h"

namespace RotwkDuration
{
inline constexpr unsigned int FRAMES_PER_SECOND = LogicRate::FRAMES_PER_SECOND;
inline constexpr unsigned int MSECS_PER_FRAME = 1000 / FRAMES_PER_SECOND;

inline constexpr unsigned int retailFrames(unsigned int msecs)
{
	return msecs / MSECS_PER_FRAME + (msecs % MSECS_PER_FRAME != 0);
}

inline constexpr unsigned int clipReloadFrames(unsigned int frames, bool initial = false)
{
	return initial ? frames : frames - frames % 3;
}
}
