#pragma once

#include <algorithm>

#include "Common/RotwkDuration.h"

namespace WeaponCadenceRules
{
inline constexpr unsigned MSECS_PER_FRAME = RotwkDuration::MSECS_PER_FRAME;
inline constexpr unsigned PRE_ATTACK_HEAD_START = 1;
inline constexpr unsigned STATE_CHANGE_FRAMES = 2;

inline constexpr unsigned wholeFrames(unsigned msecs)
{
	return msecs / MSECS_PER_FRAME;
}

inline constexpr unsigned preAttackFrames(unsigned msecs)
{
	return RotwkDuration::retailFrames(msecs);
}

inline constexpr unsigned shotCooldownFrames(unsigned delayMsecs, unsigned firingDurationMsecs)
{
	return std::max(wholeFrames(delayMsecs), preAttackFrames(firingDurationMsecs)) + STATE_CHANGE_FRAMES;
}

inline constexpr bool appliesTo(bool preAttackPerShot, int clipSize, unsigned delayMsecs)
{
	return preAttackPerShot && clipSize == 0 && delayMsecs > 0;
}
}
