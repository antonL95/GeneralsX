#pragma once

namespace MeasuredTraceRules
{
struct Candidate
{
	float distance;
	bool dying;
};

inline bool isTracked(bool destroyed, bool dying, bool followsAfterDeath)
{
	return !destroyed && (!dying || followsAfterDeath);
}

inline bool isBetterMatch(const Candidate& candidate, const Candidate& best)
{
	if (candidate.dying != best.dying)
		return !candidate.dying;
	return candidate.distance < best.distance;
}
}
