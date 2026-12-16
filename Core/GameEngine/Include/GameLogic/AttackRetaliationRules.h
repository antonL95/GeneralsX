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
}
