#pragma once

namespace RetailSkirmishBuildRules
{
inline constexpr bool shouldRecruitHero(int phase, bool needsArmy)
{
	return phase > 0 && !needsArmy;
}

inline constexpr bool shouldBuildFortressExpansion(int phase, int farms, int soldierCount)
{
	return phase > 0 && farms >= 2 && soldierCount >= 2;
}

inline constexpr int desiredStructureCount(int phase, bool hasOpeningLayout, int openingLayoutCount, bool producesArmy)
{
	if (phase == 0 && hasOpeningLayout)
		return openingLayoutCount;
	return producesArmy ? 1 : 0;
}
}
