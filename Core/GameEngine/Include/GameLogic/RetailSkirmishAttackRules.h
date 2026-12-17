#pragma once

namespace RetailSkirmishAttackRules
{
inline constexpr int RUSH_HOME_DEFENSE_RESERVE = 2;
inline constexpr int RUSH_ATTACK_WAVE_CAP = 5;

inline unsigned int enemyStartMinFrame(unsigned int rushDurationFrames)
{
	return (rushDurationFrames * 3u) / 5u;
}

inline int rushAttackRecruitCap(int readyCount, int phase, int configuredMaximum)
{
	int cap = configuredMaximum > 0 ? configuredMaximum : readyCount;
	if (phase == 0)
	{
		const int afterReserve = readyCount > RUSH_HOME_DEFENSE_RESERVE
			? readyCount - RUSH_HOME_DEFENSE_RESERVE
			: 0;
		if (afterReserve < cap)
			cap = afterReserve;
		if (configuredMaximum == 0 && RUSH_ATTACK_WAVE_CAP < cap)
			cap = RUSH_ATTACK_WAVE_CAP;
	}
	return cap > 0 ? cap : 0;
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
