#pragma once

namespace SlavedGuardRules
{
enum class GuardOrderKind
{
	None,
	Move,
	AttackMove,
};

inline GuardOrderKind selectGuardOrder(bool needsGuardOrder, float guardMaxRange, float distToMasterSquared)
{
	if (!needsGuardOrder)
		return GuardOrderKind::None;
	if (guardMaxRange > 0.0f && distToMasterSquared <= guardMaxRange * guardMaxRange)
		return GuardOrderKind::AttackMove;
	return GuardOrderKind::Move;
}
}
