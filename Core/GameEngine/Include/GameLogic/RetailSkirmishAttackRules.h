#pragma once

namespace RetailSkirmishAttackRules
{
inline bool shouldAddEnemyStartCandidate(bool hasVisibleEnemyStructure)
{
	return !hasVisibleEnemyStructure;
}

inline bool shouldDropEnemyStartTarget(
	bool isEnemyStartTarget,
	bool lostOpponent,
	bool teamGone,
	bool opponentHasVisibleStructure)
{
	return isEnemyStartTarget && (lostOpponent || teamGone || opponentHasVisibleStructure);
}

inline bool shouldRecruitHeroesForTarget(bool isEnemyStructureSlot, bool isDefense)
{
	return isEnemyStructureSlot || isDefense;
}
}
