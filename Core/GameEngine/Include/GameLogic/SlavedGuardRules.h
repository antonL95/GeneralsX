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

struct GuardScope
{
	float guardMaxRange = 0.0f;
	float wanderRange = 0.0f;
	float leashRange = 0.0f;
	bool hasOffset = false;
	bool masterIsMobile = false;
	bool masterIsContained = false;
};

inline bool finishesPeacefulMarch(const GuardScope& scope)
{
	return scope.guardMaxRange > 0.0f && scope.wanderRange == 0.0f && scope.leashRange == 0.0f && !scope.hasOffset &&
		scope.masterIsMobile && !scope.masterIsContained;
}

struct GuardSituation
{
	bool finishesPeacefulMarch = false;
	bool idle = false;
	bool awayFromPost = false;
	bool outsideRange = false;
	bool attackMovesForMaster = false;
	bool attackStatus = false;
	bool hasVictim = false;
	bool goalAwayFromPost = false;
};

inline bool needsGuardOrder(const GuardSituation& guard)
{
	if (guard.idle)
		return guard.awayFromPost || guard.outsideRange;
	if (guard.finishesPeacefulMarch && guard.attackMovesForMaster)
		return guard.outsideRange && (guard.attackStatus || guard.hasVictim);
	return guard.outsideRange && (guard.hasVictim || guard.goalAwayFromPost);
}

inline GuardOrderKind guardOrderFor(const GuardSituation& guard, float guardMaxRange, float distToMasterSquared)
{
	if (guard.finishesPeacefulMarch && guard.idle)
		return needsGuardOrder(guard) ? GuardOrderKind::AttackMove : GuardOrderKind::None;
	return selectGuardOrder(needsGuardOrder(guard), guardMaxRange, distToMasterSquared);
}
}
