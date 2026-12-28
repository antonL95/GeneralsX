#pragma once

#include <algorithm>

namespace BuildingReachRules
{
inline bool startsGuardScan(bool stances, bool member, bool activeOrder)
{
	return stances && !member && !activeOrder;
}

template<typename Draw>
inline unsigned firstGuardScan(unsigned entry, unsigned rate, bool afterAttack, Draw draw)
{
	return entry + (afterAttack ? 1u : std::max(1u, static_cast<unsigned>(draw(rate))));
}

inline unsigned nextGuardScan(unsigned now, unsigned rate)
{
	return now + std::max(1u, rate);
}

inline bool finishingBlow(unsigned frame, unsigned lastShot, unsigned duration, bool member)
{
	return !member && lastShot != 0 && frame - lastShot < duration;
}

inline bool holdAfterShot(unsigned frame, unsigned lastShot, unsigned duration, bool member, bool dead)
{
	return dead && frame == lastShot && finishingBlow(frame, lastShot, duration, member);
}

struct MathOps
{
	float (*sqrt)(float);
};

enum class ShapeKind
{
	Sphere,
	Cylinder,
	Box,
};

struct PartSpec
{
	ShapeKind kind;
	float centerX;
	float centerY;
	float centerZ;
	float majorRadius;
	float minorRadius;
	float height;
	float cosAngle;
	float sinAngle;
};

inline float absFloat(float value)
{
	return value < 0.0f ? -value : value;
}

inline float compoundBoundingCircleRadius2D(float x, float y, const PartSpec* parts, unsigned count, const MathOps& math)
{
	float radius = 0.0f;
	for (unsigned i = 0; i < count; ++i)
	{
		const auto& part = parts[i];
		const float dx = part.centerX - x;
		const float dy = part.centerY - y;
		const float extent = part.kind == ShapeKind::Box ?
			math.sqrt(part.majorRadius * part.majorRadius + part.minorRadius * part.minorRadius) : part.majorRadius;
		radius = std::max(radius, math.sqrt(dx * dx + dy * dy) + extent);
	}
	return radius;
}

inline float minimumRangeSourceRadius(bool siege, float major, float bounding)
{
	return siege ? major : bounding;
}

struct SiegeBox
{
	float major;
	float minor;
	float offset;
};

inline float siegeBoxGap(float dx, float dy, float cosAngle, float sinAngle, const SiegeBox& box, float targetRadius,
	const MathOps& math)
{
	const float along = absFloat(dx * cosAngle + dy * sinAngle - box.offset);
	const float across = absFloat(dy * cosAngle - dx * sinAngle);
	const float length = box.major + absFloat(box.offset);
	const float apart = math.sqrt(along * along + across * across);
	const float corner = apart > 0.0f ? apart - (length * along + box.minor * across) / apart : -length;
	return std::max({corner, along - length, across - box.minor}) - targetRadius;
}

struct BuildingShot
{
	bool structure = false;
	bool wall = false;
	bool contactWeapon = false;
	bool hordeAnchor = false;
	bool unmeasuredSingleShape = false;
	float minimumRange = 0.0f;
};

inline bool measuresWholeBuilding(const BuildingShot& shot)
{
	return shot.structure && !shot.wall && !shot.contactWeapon && !shot.hordeAnchor && !shot.unmeasuredSingleShape &&
		shot.minimumRange <= 0.0f;
}

inline bool isUnmeasuredSingleShape(float buildingX, float buildingY, const PartSpec* parts, unsigned count)
{
	if (count != 1u)
		return false;
	const PartSpec& part = parts[0];
	if (part.kind != ShapeKind::Box)
		return part.kind == ShapeKind::Sphere;
	constexpr float straight = 0.001f;
	const bool turned = absFloat(part.sinAngle) > straight;
	const bool offset = part.centerX != buildingX || part.centerY != buildingY;
	return turned || (part.cosAngle < 0.0f && offset);
}

inline float shotGapToBuilding(float x, float y, float sourceRadius, float buildingX, float buildingY,
	const PartSpec* parts, unsigned count, const MathOps& math)
{
	if (count == 1u && parts[0].kind == ShapeKind::Box)
	{
		const PartSpec& box = parts[0];
		const float shiftX = box.centerX - buildingX;
		const float shiftY = box.centerY - buildingY;
		const float dx = x - box.centerX;
		const float dy = y - box.centerY;
		const float along = absFloat(dx * box.cosAngle + dy * box.sinAngle);
		const float across = absFloat(dy * box.cosAngle - dx * box.sinAngle);
		const float length = box.majorRadius + absFloat(shiftX * box.cosAngle + shiftY * box.sinAngle);
		const float width = box.minorRadius + absFloat(shiftY * box.cosAngle - shiftX * box.sinAngle);
		const float apart = math.sqrt(along * along + across * across);
		const float corner = apart > 0.0f ? apart - (length * along + width * across) / apart : -length;
		return std::max({corner, along - length, across - width}) - sourceRadius;
	}
	const float dx = x - buildingX;
	const float dy = y - buildingY;
	return math.sqrt(dx * dx + dy * dy) - sourceRadius -
		compoundBoundingCircleRadius2D(buildingX, buildingY, parts, count, math);
}

inline bool siegeGoalFarEnough(float gap, float undersizedMinimum)
{
	return gap >= undersizedMinimum;
}

inline bool siegeGoalNearEnough(float gap, float height, float undersizedRange)
{
	const float near = std::max(gap, 0.0f);
	return near * near + height * height <= undersizedRange * undersizedRange;
}

struct StandingSiege
{
	bool againstOwnTarget = false;
	bool againstWall = false;
	bool reloadsAfterShot = false;

	bool isMeasuredByTurnedBox() const
	{
		return againstOwnTarget && !againstWall && !reloadsAfterShot;
	}
};

struct Point2D
{
	float x;
	float y;
};

inline bool siegeGoalLeavesPlace(Point2D source, Point2D goal)
{
	constexpr float shortestTravel = 5.0f;
	const float dx = goal.x - source.x;
	const float dy = goal.y - source.y;
	return dx * dx + dy * dy >= shortestTravel * shortestTravel;
}

inline Point2D siegeRouteEntry(Point2D source, Point2D target, float targetRadius, const MathOps& math)
{
	constexpr float clearance = 10.0f;
	const float dx = source.x - target.x;
	const float dy = source.y - target.y;
	const float apart = math.sqrt(dx * dx + dy * dy);
	if (apart <= 0.0f)
		return target;
	const float reach = (targetRadius + clearance) / apart;
	return {target.x + dx * reach, target.y + dy * reach};
}

inline float circleGapSquared2D(float dx, float dy, float sourceRadius, float targetRadius, const MathOps& math)
{
	const float gap = math.sqrt(dx * dx + dy * dy) - sourceRadius - targetRadius;
	return gap > 0.0f ? gap * gap : 0.0f;
}

inline float surfaceDistance2D(float px, float py, const PartSpec& part, const MathOps& math)
{
	const float dx = px - part.centerX;
	const float dy = py - part.centerY;
	if (part.kind == ShapeKind::Box)
	{
		const float localX = dx * part.cosAngle + dy * part.sinAngle;
		const float localY = -dx * part.sinAngle + dy * part.cosAngle;
		const float excessX = absFloat(localX) - part.majorRadius;
		const float excessY = absFloat(localY) - part.minorRadius;
		const float clampedX = excessX > 0.0f ? excessX : 0.0f;
		const float clampedY = excessY > 0.0f ? excessY : 0.0f;
		if (clampedX == 0.0f && clampedY == 0.0f)
			return 0.0f;
		return math.sqrt(clampedX * clampedX + clampedY * clampedY);
	}
	const float dist = math.sqrt(dx * dx + dy * dy);
	return dist > part.majorRadius ? dist - part.majorRadius : 0.0f;
}

inline float surfaceDistance3D(float px, float py, float pz, const PartSpec& part, const MathOps& math)
{
	const float horiz = surfaceDistance2D(px, py, part, math);
	float vert = 0.0f;
	if (pz < part.centerZ)
		vert = part.centerZ - pz;
	else if (pz > part.centerZ + part.height)
		vert = pz - (part.centerZ + part.height);
	if (horiz == 0.0f && vert == 0.0f)
		return 0.0f;
	return math.sqrt(horiz * horiz + vert * vert);
}

inline float nearestSurfaceDistance2D(float px, float py, float sourceRadius,
	const PartSpec* parts, unsigned int count, const MathOps& math)
{
	if (!parts || count == 0u)
		return 0.0f;
	float best = surfaceDistance2D(px, py, parts[0], math);
	for (unsigned int i = 1u; i < count; ++i)
	{
		const float candidate = surfaceDistance2D(px, py, parts[i], math);
		if (candidate < best)
			best = candidate;
	}
	const float radius = sourceRadius > 0.0f ? sourceRadius : 0.0f;
	return best > radius ? best - radius : 0.0f;
}

inline float nearestSurfaceDistance3D(float px, float py, float pz, float sourceRadius,
	const PartSpec* parts, unsigned int count, const MathOps& math)
{
	if (!parts || count == 0u)
		return 0.0f;
	float best = surfaceDistance3D(px, py, pz, parts[0], math);
	for (unsigned int i = 1u; i < count; ++i)
	{
		const float candidate = surfaceDistance3D(px, py, pz, parts[i], math);
		if (candidate < best)
			best = candidate;
	}
	const float radius = sourceRadius > 0.0f ? sourceRadius : 0.0f;
	return best > radius ? best - radius : 0.0f;
}

inline float directionalTargetRadius2D(float px, float py, float targetX, float targetY,
	const PartSpec* parts, unsigned int count, const MathOps& math)
{
	if (!parts || count == 0u)
		return 0.0f;
	const float dx = px - targetX;
	const float dy = py - targetY;
	const float centerDist = math.sqrt(dx * dx + dy * dy);
	const float surfaceDist = nearestSurfaceDistance2D(px, py, 0.0f, parts, count, math);
	return centerDist > surfaceDist ? centerDist - surfaceDist : 0.0f;
}

inline bool usesStructureCollisionGate(bool isContactWeapon, bool isMeleeWeapon, bool targetIsStructure)
{
	return isContactWeapon && !isMeleeWeapon && targetIsStructure;
}

inline bool usesCenterApproach(bool isContactWeapon, bool isMeleeWeapon, bool targetIsStructure)
{
	return isContactWeapon && !(isMeleeWeapon && targetIsStructure);
}

inline bool usesSelfOriginSplash(bool damageDealtAtSelfPosition, bool hasSource)
{
	return damageDealtAtSelfPosition && hasSource;
}

struct ShapeState
{
	bool additional = false;
	bool offset = false;
	bool box = false;
	bool active = true;
	bool bookending = false;
	bool scripted = false;
	bool upgraded = false;
};

inline constexpr bool isPlainShape(const ShapeState& shape)
{
	return !shape.additional && !shape.offset && !shape.box && shape.active && !shape.bookending && !shape.scripted &&
		!shape.upgraded;
}

struct Striker
{
	float x;
	float y;
	float centerZ;
	float circle;
};

inline bool ringReachesStructure(const Striker& striker, float ring,
	const PartSpec* parts, unsigned int count, const MathOps& math)
{
	return count > 0u && nearestSurfaceDistance3D(striker.x, striker.y, striker.centerZ, striker.circle, parts, count, math) < ring;
}

inline constexpr float kInfantryMeleeApproachRange = 11.5f;

inline float approachAttackRange(float attackRange, bool isMeleeWeapon, bool isInfantry, bool targetIsStructure,
	bool isHordeMember = false, bool isMountedHero = false)
{
	if (isMeleeWeapon && (isInfantry || isMountedHero) && targetIsStructure && !isHordeMember && attackRange > kInfantryMeleeApproachRange)
		return kInfantryMeleeApproachRange;
	return attackRange;
}

inline constexpr unsigned int kSingleUnitInitialAimFrames = 1u;

inline bool skipsContactAimOnEnter(bool isMeleeWeapon, bool turnsWhileStanding, bool needsTurn)
{
	return !isMeleeWeapon || (!turnsWhileStanding && needsTurn);
}

inline unsigned int meleeAimReadyFrame(bool isMeleeWeapon, bool isBetweenShotsOrReloading, unsigned int enterFrame)
{
	if (!isMeleeWeapon || isBetweenShotsOrReloading)
		return 0u;
	return enterFrame + kSingleUnitInitialAimFrames;
}

inline float hordeMemberAimTolerance(float aimDelta, float turnPerFrame)
{
	return std::max(aimDelta, 0.5f * turnPerFrame);
}

inline constexpr unsigned int kHordeMemberTurnStepFrames = 2u;

inline unsigned int hordeMemberAimDuration(float absAngle, float aimDelta, float turnPerFrame)
{
	unsigned int frames = 1u;
	if (turnPerFrame <= 0.0f)
		return frames;
	for (float excess = absAngle - hordeMemberAimTolerance(aimDelta, turnPerFrame); excess > 0.0f; excess -= turnPerFrame)
		frames += kHordeMemberTurnStepFrames;
	return frames;
}

inline unsigned int hordeMemberFireStartFrame(unsigned int enterFrame)
{
	return enterFrame + (enterFrame & 1u);
}

inline bool needsRangedMemberAim(bool melee, bool member, bool container, unsigned int lastShot, bool newTarget = false)
{
	return !melee && member && !container && (lastShot == 0 || newTarget);
}

inline bool startsRangedShotOnEvenFrame(bool eligible, bool ready)
{
	return eligible && ready;
}

inline unsigned int rangedAimReadyFrame(bool eligible, bool ready, unsigned int enterFrame)
{
	return eligible && ready ? enterFrame : 0u;
}

inline unsigned int rangedHandOverFrame(bool external, bool orderedAtBirth, bool ownTarget, unsigned int frame)
{
	return (external ? !orderedAtBirth : ownTarget) ? frame : 0u;
}

inline unsigned int repeatedHandOverFrame(bool sameEnemy, unsigned int previous, unsigned int fresh)
{
	return sameEnemy ? previous : fresh;
}

inline bool keepsVictimOnOrder(bool attacking, bool exactTarget, bool inTargetHorde, bool meleeWeapon)
{
	return attacking && (exactTarget || (inTargetHorde && !meleeWeapon));
}

inline bool holdsRangedOrder(unsigned int frame, unsigned int orderFrame, bool meleeWeapon)
{
	return !meleeWeapon && orderFrame != 0u && frame == orderFrame;
}

inline bool handsOverRangedOrder(unsigned int frame, unsigned int orderFrame, bool meleeWeapon)
{
	return !meleeWeapon && orderFrame != 0u && frame == orderFrame + 1u;
}

inline bool waitingForInitialClipAim(unsigned int frame, unsigned int clipReadyFrame)
{
	return frame <= clipReadyFrame;
}
}
