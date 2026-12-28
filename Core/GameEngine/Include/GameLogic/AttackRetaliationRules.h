#pragma once

#include "Common/RetailAIKindOf.h"

namespace AttackRetaliationRules
{
inline constexpr bool canStartRetaliation(bool ableToAttack, bool canAttackSpecificObject)
{
	return ableToAttack && canAttackSpecificObject;
}

inline constexpr bool canAdvanceTowardTarget(bool ableToAttack, bool isProjectile)
{
	return isProjectile || ableToAttack;
}

inline constexpr bool allowsIdleAutoAcquire(bool hasIdleFlag, bool hasStances)
{
	return hasIdleFlag || hasStances;
}

struct OpenGroundCloak
{
	int cloakModules = 0;
	int aiKind = -1;
	bool idleFlag = false;
	bool stances = false;
	bool stealthModule = false;
	bool camouflage = false;
	bool startsActive = false;
	bool broadcasts = false;
	bool needsUpgrade = false;
	bool needsTrees = false;
	bool hidesUnitNow = false;
};

inline constexpr bool looksAroundWhileCloaked(const OpenGroundCloak& cloak)
{
	return cloak.cloakModules == 1 && cloak.aiKind != RetailAIKindOf::FLYERS && cloak.idleFlag && cloak.stances &&
		!cloak.stealthModule && cloak.camouflage && cloak.startsActive && !cloak.broadcasts &&
		!cloak.needsUpgrade && !cloak.needsTrees && cloak.hidesUnitNow;
}

struct RefusedTarget
{
	unsigned int id = 0;
	unsigned int until = 0;
	unsigned int marchUntil = 0;

	bool marches(unsigned int now, bool waitingForPath)
	{
		if (now >= marchUntil)
			return false;
		if (waitingForPath)
			marchUntil = now + 2;
		return true;
	}

	bool blocks(unsigned int target, unsigned int now) const
	{
		return target != 0 && target == id && now < until;
	}

	void refuse(unsigned int target, unsigned int now, unsigned int wait)
	{
		id = target;
		until = now + (wait > 0 ? wait : 1);
		marchUntil = now + 2;
	}
};

struct BuildingAcquire
{
	bool freeIdleScan;
	bool hasAttackBuildingsFlag;
	bool hasStances;
	bool isHorde;
	bool isArcherKind;
	bool isArcherAIKind;
};

inline constexpr bool allowsBuildingAcquire(const BuildingAcquire& unit)
{
	if (unit.freeIdleScan)
		return !unit.isArcherAIKind && (unit.hasAttackBuildingsFlag || unit.hasStances);
	if (unit.hasAttackBuildingsFlag)
		return true;
	if (!unit.hasStances)
		return false;
	return !(unit.isHorde && (unit.isArcherKind || unit.isArcherAIKind));
}

inline constexpr bool rejectsIdleSiegeBuildingInsideMinRange(bool calledDuringIdle, bool isMobile,
	bool isStructure, bool isSiegeEngine, bool targetIsStructure, bool hasUsableWeaponNotTooClose)
{
	if (!calledDuringIdle || !isMobile || isStructure || !isSiegeEngine || !targetIsStructure)
		return false;
	return !hasUsableWeaponNotTooClose;
}

struct FarThrower
{
	bool freeIdleScan;
	bool mobileUnit;
	bool siegeEngine;
	bool monster;
	float firstWeaponMinimum;
	bool firstWeaponForComputer;
	bool hasCloseThrow;
};

inline constexpr bool isMobileSiegeMonster(const FarThrower& unit)
{
	return unit.mobileUnit && unit.siegeEngine && unit.monster;
}

inline constexpr bool picksPastMinimumRange(const FarThrower& unit)
{
	return unit.freeIdleScan && isMobileSiegeMonster(unit) &&
		unit.firstWeaponMinimum > 0.0f && unit.firstWeaponForComputer && unit.hasCloseThrow;
}

struct AlternateWeapon
{
	float minimum;
	float damage;
	bool forComputer;
};

inline constexpr bool isCloseThrow(const AlternateWeapon& weapon)
{
	return weapon.minimum <= 0.0f && weapon.damage > 0.0f && weapon.forComputer;
}

struct MoodCheck
{
	unsigned nextFrame;
	bool drawPending;
};

inline constexpr MoodCheck lookEarly(const MoodCheck& check, unsigned frame)
{
	return {frame, check.drawPending};
}

inline constexpr bool comesBeforeBuildings(bool structure, int aiKind)
{
	return !structure && aiKind != RetailAIKindOf::PATROL;
}

struct TargetScan
{
	bool idle;
	bool hero;
	bool retaliating;
	bool attackMove;
	bool independentTurret;
};

inline constexpr bool weighsWholeCircles(const TargetScan& scan)
{
	return scan.idle && scan.hero && !scan.retaliating && !scan.attackMove && !scan.independentTurret;
}

template<class Search>
auto idleTarget(bool calledDuringIdle, bool hero, Search search)
{
	if (calledDuringIdle && hero)
		if (auto unit = search(true))
			return unit;
	return search(false);
}

struct IdleMoodCandidate
{
	bool isStructure;
	bool hasUsableWeaponNotTooClose;
};

inline constexpr int selectIdleMoodCandidate(bool calledDuringIdle, bool isMobile, bool isStructure,
	bool isSiegeEngine, const IdleMoodCandidate* candidatesByDistance, int count)
{
	if (!candidatesByDistance || count <= 0)
		return -1;
	const IdleMoodCandidate& nearest = candidatesByDistance[0];
	if (rejectsIdleSiegeBuildingInsideMinRange(calledDuringIdle, isMobile, isStructure, isSiegeEngine,
		nearest.isStructure, nearest.hasUsableWeaponNotTooClose))
		return -1;
	return 0;
}
}
