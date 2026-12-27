#pragma once

namespace RetailSkirmishAttackRules
{
inline constexpr int RUSH_HOME_DEFENSE_RESERVE = 2;
inline constexpr int RUSH_ATTACK_WAVE_MIN_UNITS = 3;
inline constexpr int RUSH_ATTACK_WAVE_CAP = 5;
inline constexpr unsigned int RUSH_ATTACK_WAVE_COOLDOWN_FRAMES = 250u;
inline constexpr unsigned int POST_RUSH_ATTACK_WAVE_COOLDOWN_FRAMES = 250u;

inline constexpr int TARGET_MAP_SPLITS = 3;

struct TargetPlace
{
	int depth = 0;
	float y = 0.0f;
	float x = 0.0f;

	constexpr bool precedes(const TargetPlace& other) const
	{
		if (depth != other.depth)
			return depth < other.depth;
		if (y != other.y)
			return y < other.y;
		return x < other.x;
	}
};

inline constexpr int mapSplitDepth(float position, float radius, float low, float high)
{
	for (int depth = 0; depth < TARGET_MAP_SPLITS; ++depth)
	{
		const float middle = 0.5f * (low + high);
		if (position + radius <= middle)
			high = middle;
		else if (position - radius >= middle)
			low = middle;
		else
			return depth;
	}
	return TARGET_MAP_SPLITS;
}

inline constexpr TargetPlace targetPlace(float x, float y, float radius, float lowX, float lowY, float highX, float highY)
{
	const int depthX = mapSplitDepth(x, radius, lowX, highX);
	const int depthY = mapSplitDepth(y, radius, lowY, highY);
	return {depthX < depthY ? depthX : depthY, y, x};
}

inline constexpr bool replacesCombatTarget(float score, float bestScore, float distance, float bestDistance)
{
	return score > bestScore || (score == bestScore && distance == bestDistance);
}

class TwinChoice
{
public:
	template<class Target, class PlaceOf>
	void offer(Target*& chosen, Target* twin, PlaceOf placeOf)
	{
		if (twin == chosen)
			return;
		if (!m_placed)
			m_place = placeOf(*chosen);
		m_placed = true;
		const TargetPlace place = placeOf(*twin);
		if (!place.precedes(m_place))
			return;
		chosen = twin;
		m_place = place;
	}

private:
	TargetPlace m_place;
	bool m_placed = false;
};

inline constexpr bool comesBeforeTwin(float distance, float twinDistance, float score, float twinScore)
{
	return distance < twinDistance || score > twinScore;
}

template<class Target, class IsBeaten>
Target* settleTwin(Target* first, Target* twin, IsBeaten isBeaten)
{
	return twin != first && isBeaten(*twin) ? first : twin;
}

inline constexpr bool isLandAttackWaveUnit(bool isShip)
{
	return !isShip;
}

inline constexpr int rushAttackMinReadyUnits(int phase, int minWaveUnits, bool targetHasStructure = true)
{
	return (phase == 0 && targetHasStructure) ? minWaveUnits + RUSH_HOME_DEFENSE_RESERVE : minWaveUnits;
}

inline unsigned int enemyStartMinFrame(unsigned int rushDurationFrames)
{
	return (rushDurationFrames * 3u) / 5u;
}

inline unsigned int attackWaveCooldownFrames(int phase)
{
	return phase == 0 ? RUSH_ATTACK_WAVE_COOLDOWN_FRAMES : POST_RUSH_ATTACK_WAVE_COOLDOWN_FRAMES;
}

inline bool canLaunchAttackWave(
	unsigned int frame,
	unsigned int lastWaveFrame,
	int phase,
	bool targetHasStructure = true)
{
	if (!targetHasStructure || lastWaveFrame == 0u)
		return true;
	return frame >= lastWaveFrame && (frame - lastWaveFrame) >= attackWaveCooldownFrames(phase);
}

inline int rushAttackRecruitCap(
	int readyCount,
	int phase,
	int configuredMaximum,
	bool targetHasStructure = true,
	int minWaveUnits = RUSH_ATTACK_WAVE_MIN_UNITS)
{
	int cap = configuredMaximum > 0 ? configuredMaximum : readyCount;
	if (phase == 0 && targetHasStructure)
	{
		const int afterReserve = readyCount > RUSH_HOME_DEFENSE_RESERVE
			? readyCount - RUSH_HOME_DEFENSE_RESERVE
			: 0;
		if (afterReserve < cap)
			cap = afterReserve;
		if (configuredMaximum == 0 && RUSH_ATTACK_WAVE_CAP < cap)
			cap = RUSH_ATTACK_WAVE_CAP;
		const int minLeave = (configuredMaximum > 0 && configuredMaximum < minWaveUnits)
			? configuredMaximum
			: minWaveUnits;
		if (cap < minLeave)
			return 0;
	}
	return cap > 0 ? cap : 0;
}

inline bool shouldAddEnemyStartCandidate(
	bool hasVisibleEnemyStructure,
	bool hasOwnedStructure,
	unsigned int frame = 0,
	unsigned int rushDurationFrames = 0,
	bool targetHasStructure = true)
{
	const unsigned int minFrame = targetHasStructure ? enemyStartMinFrame(rushDurationFrames) : 0u;
	return !hasVisibleEnemyStructure && hasOwnedStructure &&
		frame >= minFrame;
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
