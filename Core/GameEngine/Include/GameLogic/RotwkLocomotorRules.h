#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>

namespace RotwkLocomotorRules
{
inline constexpr float FULL_TURN = 6.28318530718f;
inline constexpr int NO_FORMATION_PRIORITY = 0;
inline constexpr int DEFAULT_FORMATION_PRIORITY = 7;
inline constexpr unsigned int DEFAULT_DURATION_FRAMES = 5;
inline constexpr float NO_GOAL_DISTANCE = -1.0f;
inline constexpr float SLOW_DOWN_FACTOR = 1.05f;

inline bool usesMountedPause(bool wheels, bool backwards, bool contained, bool mount)
{
	return wheels && !backwards && !contained && mount;
}

inline float mountedPauseSpeed(float speed, bool positionGoal, bool waitingForPath)
{
	return positionGoal || waitingForPath ? speed : 0.0f;
}

inline float steeringSpeed(float velocity, float scalarSpeed, bool mountedTravelFloor)
{
	return mountedTravelFloor ? scalarSpeed : velocity;
}

struct FreeWalk
{
	bool defaultPhysics = false;
	bool hero = false;
	bool contained = false;
	bool twoLegs = false;
	bool plainMove = false;
	bool hasTarget = false;
	bool onGround = false;
	bool charging = false;
};

inline bool keepsTravelSpeedAtRest(const FreeWalk& walk)
{
	return walk.defaultPhysics && walk.hero && !walk.contained && walk.twoLegs && walk.plainMove &&
		!walk.hasTarget && walk.onGround && !walk.charging;
}

inline float speedKeptOnArrival(float remaining, float step, float closeEnough, float speed)
{
	return remaining <= step + closeEnough ? speed : 0.0f;
}

inline float freeRestartSpeed(bool freeWalk, float velocity, float kept)
{
	return freeWalk && velocity < 0.01f ? kept : 0.0f;
}

inline float mountedTurnSpeed(float desiredSpeed, float angle, bool starting, bool contained, float remaining)
{
	const float startAngle = contained ? remaining : angle;
	const float adjusted = starting ? 2.0f * startAngle : angle;
	return desiredSpeed * std::max(0.0f, 1.0f - adjusted / (FULL_TURN / 8.0f));
}

inline float forwardLegSpeed(float vx, float vy, float dx, float dy)
{
	return vx * dx + vy * dy;
}

inline bool holdFirstStepHeading(float speed, float x, float y, float dx, float dy)
{
	const float start = std::abs(dx) >= std::abs(dy) ? x : y;
	return speed < 0.01f && start >= 512.0f && start <= 2048.0f;
}

inline bool holdSlantedFirstStepHeading(float speed, float dx, float dy)
{
	constexpr float STEEPEST_AXIS_WAY = 0.0222f;
	const float along = std::max(std::abs(dx), std::abs(dy));
	const float across = std::min(std::abs(dx), std::abs(dy));
	return speed < 0.01f && across > STEEPEST_AXIS_WAY * along;
}

struct MarchStart
{
	bool stepped = false;

	void begin() { stepped = false; }

	bool takeStep()
	{
		const bool first = !stepped;
		stepped = true;
		return first;
	}
};

inline bool mayHoldOnSlant(bool plainCavalryMarch, bool firstStepOfMarch)
{
	return plainCavalryMarch && firstStepOfMarch;
}

inline float cavalryCreepShare(bool plainMarch, bool fromRest, bool headingAligned)
{
	return plainMarch && fromRest && !headingAligned ? 0.125f : 0.1f;
}

inline bool hordeReformsForTurn(float angle, float maximumWithoutReform, float remaining)
{
	return std::abs(angle) > maximumWithoutReform && remaining > 20.0f;
}

inline bool shouldBrakeFootMove(float remaining, float speed, float braking, float steps)
{
	const float stoppingDistance = steps * (speed - 0.5f * (steps - 1.0f) * braking);
	return remaining - speed < stoppingDistance * SLOW_DOWN_FACTOR;
}

inline bool brakesWithExtraStep(bool hordeGait, bool horde, bool hordeMember)
{
	return !hordeGait || horde || hordeMember;
}

struct DiscreteFinalBrakingState
{
	bool isTwoLegs = false;
	bool isFourWheels = false;
	bool canMoveBackward = false;
	bool normalSet = false;
	bool mountedSet = false;
	bool chargeApproach = false;
	bool noSlowDown = false;
	float minSpeed = 0.0f;
	float braking = 0.0f;
	bool contained = false;
	bool moveToState = false;
	bool exitProductionPathState = false;
	bool hasGoalObject = false;
	bool hasPath = false;
	bool waitingForPath = false;
	bool blockedAndStuck = false;
	bool groundMovement = false;
	bool groundLayer = false;
	bool inFormation = false;
	bool isHorde = false;
	bool hasHordeAnchor = false;
	bool finalNodeMatchesGoal = false;
	bool linePassable = false;
	bool meleeAttackApproach = false;
	bool rangedAttackApproach = false;
};

inline bool usesDiscreteFinalBraking(const DiscreteFinalBrakingState& state)
{
	const bool eligibleLegs = state.isTwoLegs && state.normalSet;
	const bool eligibleWheels = state.isFourWheels && !state.canMoveBackward && (state.normalSet || state.mountedSet);
	if (!eligibleLegs && !eligibleWheels)
		return false;
	const bool approach = state.meleeAttackApproach || (state.rangedAttackApproach && state.hasGoalObject);
	return !state.chargeApproach && !state.noSlowDown && state.minSpeed == 0.0f && state.braking > 0.0f &&
		!state.contained && (state.moveToState || state.exitProductionPathState || approach) &&
		(!state.hasGoalObject || approach) && state.hasPath &&
		!state.waitingForPath && !state.blockedAndStuck && state.groundMovement && state.groundLayer &&
		!state.inFormation && (!state.isHorde || !approach) && !state.hasHordeAnchor &&
		state.finalNodeMatchesGoal && state.linePassable;
}

struct HordeAnchorDiscreteBrakingState
{
	bool isHordeAppearance = false;
	bool noSlowDown = false;
	bool backing = false;
	bool formationSlot = false;
	bool plainDestination = false;
	bool bowApproach = false;
	bool finalPathSegment = false;
	bool normalSet = false;
	bool charging = false;
	bool chargeApproach = false;
	float braking = 0.0f;
};

inline bool usesHordeAnchorDiscreteBraking(const HordeAnchorDiscreteBrakingState& state)
{
	return state.isHordeAppearance && !state.noSlowDown && !state.backing && !state.formationSlot &&
		(state.plainDestination || state.bowApproach) && state.finalPathSegment && state.normalSet &&
		!state.charging && !state.chargeApproach && state.braking > 0.0f;
}

struct FinalAnchorStep
{
	bool plainFinalBrake = false;
	float distance = 0.0f;
	float speed = 0.0f;
	float braking = 0.0f;
	float speedAlongWay = 0.0f;
};

inline bool cutsFinalAnchorStep(const FinalAnchorStep& step)
{
	constexpr float IN_LINE_WITH_THE_WAY = 0.99f;
	return step.plainFinalBrake && step.distance < std::max(0.0f, step.speed - step.braking) &&
		step.speedAlongWay >= step.speed * IN_LINE_WITH_THE_WAY;
}

inline float steeringImpulseScale(float deltaLength, float limit, const FinalAnchorStep& finalStep)
{
	return deltaLength > limit && !cutsFinalAnchorStep(finalStep) ? limit / deltaLength : 1.0f;
}

struct CavalryBend
{
	bool cavalryAnchor = false;
	bool normalSet = false;
	bool plainDestination = false;
	bool charging = false;
	bool reforming = false;
	bool combined = false;
	bool holdsHeading = false;
	bool leavesCorner = false;
	float turn = 0.0f;
	float turnRate = 0.0f;
	float maxTurnWithoutReform = 0.0f;
	float speed = 0.0f;
	float commandedSpeed = 0.0f;
};

inline bool cruisesAndFacesAheadThisFrame(const CavalryBend& bend, float goalSpeed)
{
	const bool plainMarch = bend.cavalryAnchor && bend.normalSet && bend.plainDestination && !bend.charging &&
		!bend.reforming && !bend.combined && !bend.holdsHeading;
	const bool endsThisFrame = std::abs(bend.turn) <= bend.turnRate && bend.maxTurnWithoutReform > bend.turnRate;
	const bool cruising = bend.commandedSpeed > 0.0f && std::abs(bend.speed - bend.commandedSpeed) < 0.01f;
	return plainMarch && endsThisFrame && cruising && goalSpeed >= bend.commandedSpeed;
}

inline bool keepsSpeedThroughBend(const CavalryBend& bend, float goalSpeed)
{
	return bend.turn != 0.0f && cruisesAndFacesAheadThisFrame(bend, goalSpeed);
}

inline bool carriesThroughBend(const CavalryBend& bend, float goalSpeed, float chord)
{
	const bool pathBends = bend.turn != 0.0f || chord < bend.commandedSpeed - 0.001f;
	return pathBends && cruisesAndFacesAheadThisFrame(bend, goalSpeed);
}

inline unsigned int brakingMemory(bool coasting, bool carriedThroughCorner)
{
	return (coasting ? 1u : 0u) | (carriedThroughCorner ? 2u : 0u);
}

inline float steeringSpeedAfterBend(const CavalryBend& bend, float velocity)
{
	const bool plainMarch = bend.cavalryAnchor && bend.normalSet && bend.plainDestination && !bend.charging &&
		!bend.reforming && !bend.combined;
	return bend.leavesCorner && plainMarch ? bend.speed : velocity;
}

struct RetailFootSteeringState
{
	bool contained = false;
	bool isHero = false;
	bool isInfantry = false;
	bool isHorde = false;
	bool hasHordeAnchor = false;
	bool inFormation = false;
	bool hasGoalObject = false;
	bool plainMoveState = false;
	bool attackObjectState = false;
	bool groundLayer = false;
	bool groundMovement = false;
	bool liveMeleeVictim = false;
	bool rangedAttackApproach = false;
};

inline bool usesRetailFootSteering(const RetailFootSteeringState& state)
{
	if (state.contained)
		return false;
	if (state.isHero)
		return true;
	if (state.inFormation || state.hasHordeAnchor)
		return false;
	if (state.plainMoveState && !state.hasGoalObject)
		return true;
	return !state.isHorde && state.isInfantry && state.attackObjectState && state.groundLayer && state.groundMovement &&
		(state.liveMeleeVictim || (state.rangedAttackApproach && state.hasGoalObject));
}

inline float swoopApproachMaxSpeed(bool supersonicAvailable, float supersonicMax, float activeMax)
{
	return supersonicAvailable ? supersonicMax : activeMax;
}

inline constexpr float SWOOP_APPROACH_START_FRACTION = 0.6f;
inline constexpr float SWOOP_APPROACH_CLOSING = 0.2f;
inline constexpr float SWOOP_TURN_LOSS = 1.5f;
inline constexpr float SWOOP_LOSS_RATE = 0.4f;

inline float swoopApproachRawSpeed(float raw, float cap)
{
	return raw <= 0.0f ? SWOOP_APPROACH_START_FRACTION * cap : raw + SWOOP_APPROACH_CLOSING * (cap - raw);
}

inline float advanceFlightDistance(float distance, float end, float speed, float maxSpeed)
{
	return std::min(end, distance + std::min(speed, maxSpeed));
}

inline float nextFlightSpeed(float speed, float desiredSpeed,
	float acceleration, float braking, float minSpeed, float maxSpeed, float slope)
{
	float nextSpeed = speed + std::clamp(desiredSpeed - speed, -braking, acceleration);
	nextSpeed = std::clamp(nextSpeed * (1.0f - 0.4f * slope), std::min(minSpeed, maxSpeed), maxSpeed);
	return nextSpeed;
}

inline constexpr float BIRTH_CLIMB_LIFT = 5.0f;

inline bool belowClimbHeight(float height, float preferredHeight)
{
	return height < preferredHeight * 0.5f;
}

inline bool climbsAfterBirth(float bodyOffset, float height, float preferredHeight)
{
	return bodyOffset == 0.0f && belowClimbHeight(height, preferredHeight);
}

inline constexpr unsigned SWOOP_APPROACH_TICKS = 3;
inline constexpr float FLIGHT_PATH_MAX_SPEED_SCALE = 0.9f;

inline constexpr float CLIMB_FLOOR = 5.0f;

inline float nextClimbStep(float step, float desiredSpeed, float acceleration, float braking, float cap, float slope)
{
	const float reached = step + std::clamp(desiredSpeed - step, -braking, acceleration);
	return std::clamp(FLIGHT_PATH_MAX_SPEED_SCALE * reached * (1.0f - 0.4f * slope), 0.0f, cap);
}

inline float swoopAcceleratedStep(float chain, float previousStep, float cap, float slope = 0.0f, bool sharp = false)
{
	if (cap <= 0.0f)
		return 0.0f;
	const float setSpeed = cap / FLIGHT_PATH_MAX_SPEED_SCALE;
	const float fraction = previousStep / setSpeed + 0.5f;
	const float loss = slope + (sharp ? SWOOP_TURN_LOSS : 0.0f);
	const float step = chain * fraction * (1.0f - SWOOP_LOSS_RATE * loss);
	return step < chain ? step : chain;
}

inline unsigned swoopTicksToContact(float remaining, float raw, float cap, float previousStep)
{
	for (unsigned tick = 1; tick <= SWOOP_APPROACH_TICKS; ++tick)
	{
		raw = swoopApproachRawSpeed(raw, cap);
		previousStep = swoopAcceleratedStep(raw, previousStep, cap);
		remaining -= previousStep;
		if (remaining <= 0.0f)
			return tick;
	}
	return SWOOP_APPROACH_TICKS + 1;
}

inline bool attacksInPasses(bool canSwoop, bool melee)
{
	return canSwoop || melee;
}

inline bool strikesAtContact(bool canSwoop, bool melee)
{
	return melee && !canSwoop;
}

struct ContactClip
{
	bool finished = false;

	void shotFired(bool lastOfClip) { finished = lastOfClip; }
	void clear() { finished = false; }
};

inline bool leavesContact(const ContactClip& clip, bool victimGone, unsigned lastShotFrame, unsigned frame)
{
	return (clip.finished && lastShotFrame < frame) ||
		(victimGone && lastShotFrame < frame && frame <= lastShotFrame + 2);
}

inline float centerTurnDelta(float angleDiff, float maxTurnRate)
{
	if (angleDiff > maxTurnRate)
		return maxTurnRate;
	if (angleDiff < -maxTurnRate)
		return -maxTurnRate;
	return angleDiff;
}

inline bool usesFastTurnRadius(float scalarSpeed, float actualSpeed, float maxSpeed)
{
	if (actualSpeed <= 0.0f)
		return false;
	return scalarSpeed > maxSpeed * 0.25f;
}

struct PolylineStep
{
	float x;
	float y;
	float remaining;
	bool reachedEnd;
};

inline PolylineStep advancePolylineSegment(float startX, float startY, float endX, float endY,
	float segmentLength, float remaining)
{
	if (segmentLength <= 0.0f)
		return {endX, endY, remaining, false};
	if (remaining <= segmentLength)
	{
		const float fraction = remaining / segmentLength;
		return {startX + (endX - startX) * fraction, startY + (endY - startY) * fraction, 0.0f, true};
	}
	return {endX, endY, remaining - segmentLength, false};
}

struct PathPoint
{
	float x;
	float y;
};

template<class NextPoint, class Distance, class Passable>
std::optional<PathPoint> stepThroughCorner(PathPoint start, PathPoint corner, float stepLength,
	NextPoint nextPoint, Distance distance, Passable passable)
{
	float remaining = stepLength - distance(start, corner);
	if (remaining <= 0.0f || !passable(start, corner))
		return std::nullopt;
	PathPoint place = corner;
	while (remaining > 0.0f)
	{
		const std::optional<PathPoint> next = nextPoint();
		if (!next)
			return std::nullopt;
		const PolylineStep step = advancePolylineSegment(place.x, place.y, next->x, next->y, distance(place, *next), remaining);
		const PathPoint end{step.x, step.y};
		if (!passable(place, end))
			return std::nullopt;
		place = end;
		remaining = step.remaining;
	}
	return place;
}

inline bool facesFromCenter(bool scriptedPosition, bool independentHeroMonster, bool normalGroundWheels,
	bool canMoveBackward, float speed)
{
	return scriptedPosition && independentHeroMonster && normalGroundWheels && !canMoveBackward && speed == 0.0f;
}

inline bool usesForwardOnlyFourWheelsCenterTurn(bool isFourWheels, bool canMoveBackward,
	bool mountedHero, bool independentCavalry)
{
	return isFourWheels && !canMoveBackward && !mountedHero && !independentCavalry;
}

struct ContactTurner
{
	bool fourWheels = false;
	bool normalSet = false;
	bool groundLayer = false;
	bool airborne = false;
	bool canStand = false;
	bool contained = false;
};

inline bool turnsAboutCenterToStrike(const ContactTurner& turner)
{
	return turner.fourWheels && turner.normalSet && turner.groundLayer && turner.canStand && !turner.airborne && !turner.contained;
}

struct WheelDriver
{
	bool contained = false;
	bool cavalry = false;
	bool siegeEngine = false;
	bool hero = false;
	bool monster = false;
	float pivotOffset = 0.0f;
	float minTurnSpeedFraction = -1.0f;
};

inline bool aimsWheelsFromPivot(const WheelDriver& driver)
{
	const bool turnsAtFullSpeed = driver.minTurnSpeedFraction >= 1.0f;
	const bool dragonOnFoot = driver.hero && driver.monster && driver.pivotOffset > 0.0f && turnsAtFullSpeed;
	const bool engine = driver.siegeEngine && !driver.monster;
	return !driver.contained && !driver.cavalry && (engine || dragonOnFoot);
}

inline bool startsRearApproach(float speed, float angle)
{
	return speed == 0.0f && angle > FULL_TURN / 4.0f;
}

inline float rearApproachSpeed(float desiredSpeed, float angle)
{
	const float limit = FULL_TURN / 16.0f;
	return angle >= limit ? 0.0f : desiredSpeed * (1.0f - angle / limit);
}

inline float goalStepSpeed(float goalSpeed, float distanceToGoal)
{
	return (goalSpeed > distanceToGoal && distanceToGoal >= 0.0f) ? distanceToGoal : goalSpeed;
}

struct WalkerStep
{
	float x;
	float y;
};

inline float crewBraking(float braking, float crewScale)
{
	return crewScale > 0.0f ? braking * crewScale : braking;
}

inline float walkerStepLength(float speed, float goalSpeed, float acceleration, float braking)
{
	return speed + std::clamp(goalSpeed - speed, -braking, acceleration);
}

inline bool carriesStepThroughCorner(bool roundedCorner, float stepLength, float distance)
{
	return roundedCorner && distance > 0.0f && stepLength > distance;
}

inline WalkerStep hugeWalkerStep(float dx, float dy, float distance, float speed, float goalSpeed,
	float acceleration, float braking)
{
	if (distance <= 0.0f)
		return {};
	const float next = walkerStepLength(speed, goalSpeed, acceleration, braking);
	const float scale = goalStepSpeed(next, distance) / distance;
	return {dx * scale, dy * scale};
}

inline bool shouldApplyMotiveForce(float deltaLength, float goalSpeed, bool formationSlot)
{
	return deltaLength > 0.0f || (formationSlot && goalSpeed > 0.0f);
}

inline bool shouldRotateTowardsFormationSlot(float distToGoal, float maxStep)
{
	return distToGoal > maxStep;
}

struct Authored
{
	float speedDamagedFraction = -1.0f;
	float minSpeedFraction = 0.0f;
	float minTurnSpeedFraction = -1.0f;
	float liftFraction = -1.0f;
	float liftDamagedFraction = -1.0f;
	float burningDeathRadius = 0.0f;
	float chargeSpeedFraction = 0.0f;
	float backingUpSpeedFraction = 0.75f;
	float backingUpDistanceMin = 0.0f;
	float backingUpDistanceMax = 0.0f;
	float backingUpAngle = 0.5f;
	float walkDistance = 0.0f;
	float accelDecelTrigger = 0.5f;
	float turnThreshold = FULL_TURN / 24.0f;
	float turnThresholdHighSpeed = FULL_TURN / 2.0f;
	float maxOverlappedHeight = std::numeric_limits<float>::max();
	float riverModifier = 1.0f;
	bool scalesWalls = false;
	bool useTerrainSmoothing = false;
	bool enableHighSpeedTurnModelConditions = true;
	bool burningDeathIsCavalry = false;
	bool chargeAvailable = false;
	bool chargeIgnoresCondition = false;
	bool backingUpStopWhenTurning = false;
	bool crewPowered = false;
	int formationPriority = DEFAULT_FORMATION_PRIORITY;
	unsigned int accelerationFrames = DEFAULT_DURATION_FRAMES;
	unsigned int brakingFrames = DEFAULT_DURATION_FRAMES;
	unsigned int turnFrames = DEFAULT_DURATION_FRAMES;
	unsigned int turnFramesDamaged = 0;
};

struct Resolved
{
	float maxSpeed;
	float maxSpeedDamaged;
	float minSpeed;
	float minTurnSpeed;
	float acceleration;
	float accelerationDamaged;
	float braking;
	float lift;
	float liftDamaged;
	float turnRate;
	float turnRateDamaged;
};

inline bool hasGradualRearApproach(const Authored& authored)
{
	return authored.accelerationFrames > 1 && authored.brakingFrames > 1;
}

inline float rateToReach(float speed, unsigned int frames)
{
	return frames > 0 ? speed / static_cast<float>(frames) : speed;
}

inline Resolved resolve(const Authored& authored, float speed, const Resolved& fallback)
{
	Resolved resolved = fallback;
	resolved.maxSpeed = speed;
	resolved.maxSpeedDamaged = authored.speedDamagedFraction >= 0.0f ? speed * authored.speedDamagedFraction : speed;
	resolved.minSpeed = speed * authored.minSpeedFraction;
	if (authored.minTurnSpeedFraction >= 0.0f)
		resolved.minTurnSpeed = speed * authored.minTurnSpeedFraction;
	resolved.acceleration = rateToReach(speed, authored.accelerationFrames);
	resolved.accelerationDamaged = rateToReach(resolved.maxSpeedDamaged, authored.accelerationFrames);
	if (authored.brakingFrames > 0)
		resolved.braking = speed / static_cast<float>(authored.brakingFrames);
	if (authored.liftFraction >= 0.0f)
		resolved.lift = speed * authored.liftFraction;
	if (authored.liftDamagedFraction >= 0.0f)
		resolved.liftDamaged = speed * authored.liftDamagedFraction;
	else if (authored.liftFraction >= 0.0f)
		resolved.liftDamaged = resolved.lift;
	if (authored.turnFrames > 0)
		resolved.turnRate = FULL_TURN / static_cast<float>(authored.turnFrames);
	resolved.turnRateDamaged = authored.turnFramesDamaged > 0 ? FULL_TURN / static_cast<float>(authored.turnFramesDamaged) : resolved.turnRate;
	return resolved;
}
}
