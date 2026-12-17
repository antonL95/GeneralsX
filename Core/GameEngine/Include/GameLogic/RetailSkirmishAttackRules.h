#pragma once

namespace RetailSkirmishAttackRules
{
inline unsigned int enemyStartMinFrame(unsigned int rushDurationFrames)
{
	return (rushDurationFrames * 3u) / 5u;
}

inline bool shouldAddEnemyStartCandidate(
	bool hasVisibleEnemyStructure,
	bool hasOwnedStructure,
	unsigned int frame = 0,
	unsigned int rushDurationFrames = 0)
{
	return !hasVisibleEnemyStructure && hasOwnedStructure &&
		frame >= enemyStartMinFrame(rushDurationFrames);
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
