#pragma once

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

inline constexpr bool allowsIdleBuildingAcquire(bool hasAttackBuildingsFlag, bool hasStances,
	bool isHorde, bool isArcherKind, bool isArcherAIKind)
{
	if (hasAttackBuildingsFlag)
		return true;
	if (!hasStances)
		return false;
	return !(isHorde && (isArcherKind || isArcherAIKind));
}

inline constexpr bool rejectsIdleSiegeBuildingInsideMinRange(bool calledDuringIdle, bool isMobile,
	bool isStructure, bool isSiegeEngine, bool targetIsStructure, bool hasUsableWeaponNotTooClose)
{
	if (!calledDuringIdle || !isMobile || isStructure || !isSiegeEngine || !targetIsStructure)
		return false;
	return !hasUsableWeaponNotTooClose;
}
}
