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

inline bool ridesVictimDown(const CrushApproach& approach)
{
	return approach.useCrushAttack && !approach.hordeOrMember && approach.canCrush && !approach.victimIsStructure &&
		approach.meleeWeapon;
}

inline bool continuesCrushApproach(const CrushApproach& approach)
{
	return ridesVictimDown(approach) && !approach.hasCrushContact && approach.reachesCrushSpeed;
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

enum class Gait { TwoLegs, ForwardWheels, Other };

struct HeroMount
{
	bool hero;
	bool cavalry;
	bool infantry;
	bool monster;
	Gait gait;
};

inline bool isMountedHero(const HeroMount& mount)
{
	return mount.hero && (mount.cavalry || (!mount.infantry && !mount.monster && mount.gait == Gait::ForwardWheels));
}

struct ContactWalker
{
	bool onFoot = false;
	bool mountedHero = false;
	bool monster = false;
	bool infantry = false;
	bool siegeEngine = false;
	bool singleCell = false;
	bool withinCap = true;
	bool crushes = false;
	Gait gait = Gait::Other;
};

enum class ContactWalk { No, IfTargetFits, Always };

inline ContactWalk contactWalk(const ContactWalker& walker, bool structure)
{
	if (walker.siegeEngine && !walker.monster && structure && walker.gait == Gait::ForwardWheels)
		return ContactWalk::Always;
	if (!walker.onFoot && !walker.mountedHero && !walker.monster)
		return ContactWalk::No;
	if (!walker.monster)
	{
		if (walker.onFoot && !walker.infantry && walker.gait != Gait::TwoLegs)
			return ContactWalk::No;
		if (walker.mountedHero && structure)
			return ContactWalk::Always;
		if (walker.singleCell)
			return ContactWalk::IfTargetFits;
	}
	const bool brakingGait = walker.gait == Gait::ForwardWheels || (!walker.monster && walker.gait == Gait::TwoLegs);
	if (!brakingGait || walker.siegeEngine || walker.crushes || !walker.withinCap)
		return ContactWalk::No;
	return ContactWalk::IfTargetFits;
}

inline constexpr int kWideWalkerRadius = 3;

struct WideWalker
{
	bool monster;
	bool siegeEngine;
	Gait gait;
	int uncappedRadius;
	bool singleCellVictim;
	bool ridesVictimDown;
};

inline bool walksWideToContact(const WideWalker& walker)
{
	return walker.monster && !walker.siegeEngine && walker.gait == Gait::ForwardWheels &&
		walker.uncappedRadius == kWideWalkerRadius && walker.singleCellVictim && !walker.ridesVictimDown;
}

inline bool finishesWideWalk(bool canCrush, bool victimStands, bool walking)
{
	return canCrush && victimStands && walking;
}

template<class Id>
inline Id contactWalkVictim(bool wideWalker, bool inWeaponRange, Id victim, Id none)
{
	return wideWalker && !inWeaponRange ? victim : none;
}

template<class Id, class Choose>
inline Id nextContactWalkVictim(Id walkVictim, Id previousVictim, Id victim, Id none, Choose choose)
{
	if (victim == none)
		return none;
	const bool walksToAnother = walkVictim != none && walkVictim != victim;
	return victim == previousVictim && !walksToAnother ? walkVictim : choose(victim);
}

inline constexpr bool isStandingShotSlot(int weaponSlot)
{
	return weaponSlot == 0 || weaponSlot == 1;
}

struct RangedRider
{
	bool cavalry;
	bool standingShotSlot;
	bool rangedWeapon;
	bool turretWeapon;
	bool victimInRange;
	bool victimStands;
};

inline bool shootsInsteadOfRiding(const RangedRider& rider)
{
	return rider.cavalry && rider.standingShotSlot && rider.rangedWeapon && rider.turretWeapon &&
		rider.victimInRange && rider.victimStands;
}

struct HugeWalk
{
	bool hugeWalker;
	bool monster;
	bool siegeEngine;
	bool hero;
	bool ordered;
	bool standingSingleVictim;
	bool walking;
	bool touching;
};

inline bool endsAtContactCell(const HugeWalk& walk)
{
	return walk.hugeWalker && walk.monster && !walk.siegeEngine && !walk.hero && walk.ordered &&
		walk.standingSingleVictim;
}

inline bool finishesWalkToContact(const HugeWalk& walk)
{
	return endsAtContactCell(walk) && walk.walking && !walk.touching;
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

struct AimCheck
{
	bool turns;
	bool aimed;
};

inline AimCheck checkAim(float relativeAngle, float tolerance)
{
	const bool turns = needsContactTurn(relativeAngle, tolerance);
	return {turns, !turns};
}

inline AimCheck checkFiringAnchorAim(float relativeAngle, float tolerance, bool readyToFire)
{
	return {readyToFire && needsContactTurn(relativeAngle, tolerance), true};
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
