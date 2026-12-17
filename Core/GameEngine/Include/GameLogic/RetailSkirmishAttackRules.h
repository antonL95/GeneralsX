#pragma once

namespace RetailSkirmishAttackRules
{
inline bool shouldAddEnemyStartCandidate(bool hasVisibleEnemyStructure, bool hasOwnedStructure)
{
	return !hasVisibleEnemyStructure && hasOwnedStructure;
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

inline bool shouldClearTargetSlot(bool missing, bool expired)
{
	return missing || expired;
}

inline bool canAcceptCandidateTeams(int activeTeamsForCandidate, int maxTeamsPerTarget)
{
	return activeTeamsForCandidate < maxTeamsPerTarget;
}
}
