#pragma once

#include <algorithm>
#include <utility>
#include <vector>

namespace RetailStrategicChoice
{
constexpr int SECOND_ODDS = 50;
constexpr float SECOND_MARGIN = 1000.0f;

using Candidate = std::pair<int, float>;

inline bool needsRoll(const std::vector<Candidate>& candidates)
{
	return candidates.size() >= 2;
}

inline int choose(std::vector<Candidate> candidates, int roll)
{
	if (candidates.empty())
		return -1;
	std::stable_sort(candidates.begin(), candidates.end(),
		[](const Candidate& a, const Candidate& b) { return a.second < b.second; });
	if (needsRoll(candidates) && roll <= SECOND_ODDS && candidates[1].second - candidates[0].second <= SECOND_MARGIN)
		return candidates[1].first;
	return candidates[0].first;
}
}
