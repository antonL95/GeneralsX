#pragma once

namespace MeleeApproachRules
{
struct Staging
{
	float distance;
	float threshold;

	bool required(float distanceSquared) const
	{
		return threshold > 0.0f && distanceSquared >= threshold * threshold;
	}
};

inline Staging staging(float approach, float tolerance, float radius)
{
	if (approach <= 0.0f)
		return {};
	const float distance = radius + approach;
	return {distance, distance + (tolerance > 0.0f ? tolerance : 0.0f)};
}

template<class Floor>
float snapToCell(float value, float size, Floor floorFn)
{
	return floorFn(value / size) * size + 0.5f;
}

struct CrushApproach
{
	bool useCrushAttack;
	bool hordeOrMember;
	bool canCrush;
	bool victimIsStructure;
	bool meleeWeapon;
	bool hasCrushContact;
	bool reachesCrushSpeed;
};

inline bool continuesCrushApproach(const CrushApproach& approach)
{
	return approach.useCrushAttack && !approach.hordeOrMember && approach.canCrush && !approach.victimIsStructure &&
		approach.meleeWeapon && !approach.hasCrushContact && approach.reachesCrushSpeed;
}

template<class Id>
inline bool advanceCrushApproachHold(bool active, Id currentVictim, Id invalidId, Id& heldVictim)
{
	if (currentVictim == invalidId || currentVictim != heldVictim)
		heldVictim = invalidId;
	if (!active || currentVictim == invalidId || currentVictim == heldVictim)
		return false;
	heldVictim = currentVictim;
	return true;
}

inline bool facesApproach(float forwardDistance)
{
	return forwardDistance > 0.0f;
}

inline bool needsContactTurn(float relativeAngle, float aimDelta)
{
	const float tolerance = aimDelta > 0.035f ? aimDelta : 0.035f;
	return relativeAngle <= -tolerance || relativeAngle >= tolerance;
}

inline bool canStepAlongAxis(float facingError, float reversalError, float aimDelta)
{
	return !needsContactTurn(facingError, aimDelta) || !needsContactTurn(reversalError, aimDelta);
}

inline bool canTurnDuringSwing(float error, float rate, bool withinArcs, int preAttackFrames)
{
	return withinArcs && preAttackFrames > 1 && rate > 0.0f && error >= -rate && error <= rate;
}

inline bool canOpenMonsterStage(unsigned int acceleration, unsigned int braking, float speed,
	float facingError, float reversalError, float aimDelta)
{
	return acceleration == 1 && braking == 1 && speed == 0.0f && canStepAlongAxis(facingError, reversalError, aimDelta);
}

inline bool isDirectApproach(float facingError, float travelError, float aimDelta)
{
	return !needsContactTurn(facingError, aimDelta) && !needsContactTurn(travelError, aimDelta);
}

inline bool shouldHandOver(float distanceSquared, float threshold)
{
	return threshold > 0.0f && distanceSquared < threshold * threshold;
}

inline bool followsContact(float forward, float error, bool direct)
{
	return direct && forward > 0.0f && !needsContactTurn(error, 0.0f);
}

template<class Agent, class Id, class LineCheck>
bool clearContactLine(Agent& agent, Id victim, Id invalid, LineCheck check)
{
	const Id previous = agent.getIgnoredObstacleID();
	if (previous != invalid && previous != victim)
		return false;
	agent.ignoreObstacleID(victim);
	const bool clear = check();
	agent.ignoreObstacleID(previous);
	return clear;
}

inline float chargeContactDistance(float range, float cellSize)
{
	return range + cellSize * 0.25f;
}

inline float chargeStepSpeed(float speed, float desired, float braking, bool slowing, bool coast)
{
	if (!slowing && !coast)
		return desired;
	const float reduced = slowing ? speed - braking : speed;
	const float limit = reduced > braking ? reduced : braking;
	return desired < limit ? desired : limit;
}
}
