#pragma once

#include <string>
#include <vector>

namespace AbilityRules
{
enum AbilityCondition : unsigned int
{
	ABILITY_CONDITION_MOUNTED = 1u << 0,
	ABILITY_CONDITION_WEAPON_TOGGLE = 1u << 1,
};

inline bool conditionsAllow(unsigned int required, unsigned int rejected, unsigned int current)
{
	return (current & required) == required && (current & rejected) == 0;
}

enum class QueryMode
{
	All,
	Any,
	None,
};

struct QueryCandidate
{
	bool excluded = false;
	bool nameIncluded = false;
	int includeKinds = 0;
	int includeKindsHit = 0;
	bool hasIncludeNames = false;
};

inline bool queryIncludes(QueryMode mode, const QueryCandidate& candidate)
{
	if (candidate.excluded)
		return false;
	if (candidate.nameIncluded)
		return true;
	if (candidate.includeKinds == 0)
		return mode != QueryMode::None && !candidate.hasIncludeNames;
	if (mode == QueryMode::All)
		return candidate.includeKindsHit == candidate.includeKinds;
	return candidate.includeKindsHit > 0;
}

struct RelationFilter
{
	bool self = false;
	bool allies = false;
	bool enemies = false;
	bool neutrals = false;
	bool samePlayer = false;
};

enum class Relation
{
	Self,
	SamePlayer,
	Ally,
	Enemy,
	Neutral,
};

inline bool relationAllows(const RelationFilter& filter, Relation relation)
{
	if (!filter.self && !filter.allies && !filter.enemies && !filter.neutrals && !filter.samePlayer)
		return true;
	switch (relation)
	{
		case Relation::Self:
			return filter.self || filter.samePlayer || filter.allies;
		case Relation::SamePlayer:
			return filter.samePlayer || filter.allies;
		case Relation::Ally:
			return filter.allies;
		case Relation::Enemy:
			return filter.enemies;
		case Relation::Neutral:
			return filter.neutrals;
	}
	return false;
}

inline std::string specialWeaponCondition(int which)
{
	static const char* const names[] = { "SPECIAL_WEAPON_ONE", "SPECIAL_WEAPON_TWO", "SPECIAL_WEAPON_THREE",
		"SPECIAL_WEAPON_FOUR", "SPECIAL_WEAPON_FIVE", "SPECIAL_WEAPON_SIX" };
	if (which < 1 || which > 6)
		return std::string();
	return names[which - 1];
}

inline std::string packingTypeCondition(int variation)
{
	if (variation < 1 || variation > 6)
		return std::string();
	return "PACKING_TYPE_" + std::to_string(variation);
}

inline bool repeatsTrigger(bool persistentPrep, int triggersDone, int persistentCount)
{
	return persistentPrep && triggersDone < persistentCount;
}

inline float healAmount(float maxHealth, float amount, bool asPercent)
{
	if (amount <= 0.0f)
		return 0.0f;
	return asPercent ? maxHealth * amount : amount;
}

inline int multiSelectPowerSourceIndex(const std::vector<unsigned int>& ids, const std::vector<bool>& carriesPower)
{
	int best = -1;
	for (size_t i = 0; i < ids.size() && i < carriesPower.size(); ++i)
	{
		if (carriesPower[i] && (best < 0 || ids[i] < ids[best]))
			best = static_cast<int>(i);
	}
	return best;
}

inline bool autoAbilityActive(bool startsActive, int toggledState)
{
	if (toggledState > 0)
		return true;
	if (toggledState < 0)
		return false;
	return startsActive;
}

inline bool aiSpecialPowerReady(bool moduleReady, bool retailCastAllowed, bool canUsePower, bool leavingFactory)
{
	return !leavingFactory && moduleReady && retailCastAllowed && canUsePower;
}

enum class CommandSetChoice
{
	Keep,
	UseToggle,
	Restore,
};

inline CommandSetChoice monitorCommandSet(bool conditionMet, bool usingToggleSet)
{
	if (conditionMet && !usingToggleSet)
		return CommandSetChoice::UseToggle;
	if (!conditionMet && usingToggleSet)
		return CommandSetChoice::Restore;
	return CommandSetChoice::Keep;
}

inline constexpr unsigned SIEGE_TOGGLE_FIRST_CHECK_FRAMES = 64;
inline constexpr unsigned SIEGE_TOGGLE_FIRST_CHECK_SPREAD = 8;

inline constexpr unsigned siegeToggleFirstCheckDelay(unsigned draw)
{
	return SIEGE_TOGGLE_FIRST_CHECK_FRAMES + draw;
}

inline constexpr unsigned SIEGE_TOGGLE_RETRY_SPREAD = 8;

inline constexpr unsigned siegeToggleRetryDelay(unsigned draw)
{
	return 32 + draw;
}

template<class DifficultyRoll>
inline bool toggleActivated(bool siege, bool melee, float coin, DifficultyRoll difficultyRoll)
{
	return coin > 0.5f && ((siege && !melee) || difficultyRoll());
}

struct CombatThrow
{
	bool heroTargets = false;
	bool hero = false;
	bool startsActive = false;
	unsigned unpackMilliseconds = 0;
	bool aimsAtVisibleObject = false;
};

inline constexpr bool holdsBackSlowThrow(const CombatThrow& power)
{
	constexpr unsigned slowUnpackMilliseconds = 1500;
	return power.heroTargets && power.hero && power.aimsAtVisibleObject && !power.startsActive &&
		power.unpackMilliseconds >= slowUnpackMilliseconds;
}

inline constexpr float RANGED_KILLER_MIN_DISTANCE = 100.0f;

inline constexpr bool inRangedKillerWindow(float distanceSquared, float range)
{
	return distanceSquared > RANGED_KILLER_MIN_DISTANCE * RANGED_KILLER_MIN_DISTANCE && distanceSquared <= range * range;
}

struct RangedKillerTarget
{
	float healthShare = 1.0f;
	float distanceSquared = 0.0f;
	unsigned int id = 0;
};

inline constexpr bool preferredByRangedKiller(const RangedKillerTarget& candidate, const RangedKillerTarget& best)
{
	if (candidate.healthShare != best.healthShare)
		return candidate.healthShare < best.healthShare;
	if (candidate.distanceSquared != best.distanceSquared)
		return candidate.distanceSquared < best.distanceSquared;
	return candidate.id < best.id;
}

inline bool mountButtonAllowed(bool mountedOnly, bool unmountedOnly, bool mounted)
{
	if (mountedOnly && !mounted)
		return false;
	if (unmountedOnly && mounted)
		return false;
	return true;
}
}
