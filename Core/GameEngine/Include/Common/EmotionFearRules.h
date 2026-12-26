#pragma once

#include <algorithm>

namespace EmotionFearRules
{
inline bool veteranFearImmune(bool ignoreVeterancy, int immuneRank, int subjectRank)
{
	return !ignoreVeterancy && immuneRank > 0 && subjectRank >= immuneRank;
}

inline bool fearSignalAllowed(bool isFear, bool forced, bool ignoreVeterancy, int immuneRank, int subjectRank)
{
	return forced || !isFear || !veteranFearImmune(ignoreVeterancy, immuneRank, subjectRank);
}

inline float fearDurationScale(float resistance)
{
	return 1.0f - std::clamp(resistance, -1.0f, 1.0f);
}

inline unsigned scaledFearDuration(unsigned duration, float resistance)
{
	return static_cast<unsigned>(duration * fearDurationScale(resistance));
}

inline bool radiatedFearLeavesMarchAlone(bool radiated, bool isFear, bool avoidScarer, bool horde,
	bool attackMoveOrder, bool moving, bool memberHasTarget)
{
	return radiated && isFear && avoidScarer && horde && attackMoveOrder && moving && !memberHasTarget;
}

inline bool radiatedFearApplied(bool hasTracker, bool hasMatchingNugget, bool isFear, bool ignoreVeterancy,
	int immuneRank, int subjectRank, unsigned baseDuration, float resistance)
{
	if (!hasTracker || !hasMatchingNugget)
		return false;
	if (!fearSignalAllowed(isFear, false, ignoreVeterancy, immuneRank, subjectRank))
		return false;
	return scaledFearDuration(baseDuration, resistance) > 0;
}
}
