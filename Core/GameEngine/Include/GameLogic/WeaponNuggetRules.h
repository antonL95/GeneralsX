#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace WeaponNuggetRules
{
inline bool directMeleeCreation(bool immediate, bool melee, bool projectile, unsigned delay)
{
	return immediate && melee && !projectile && delay == 0;
}

inline bool placeAtMeleeSender(bool inert, bool slaved, bool aura)
{
	return inert && slaved && aura;
}

struct FilterFacts
{
	bool ruleAll;
	bool ruleNone;
	bool wantsSelf;
	bool wantsAllies;
	bool wantsEnemies;
	bool wantsNeutrals;
	bool wantsSamePlayer;
	bool isSelf;
	bool isAlly;
	bool isEnemy;
	bool isNeutral;
	bool isSamePlayer;
	bool includedByName;
	bool excludedByName;
	bool hasIncludedKinds;
	bool includedByKind;
	bool excludedByKind;
	bool hasIncludedNames;
};

inline bool relationshipMatches(const FilterFacts& facts)
{
	const bool restricted = facts.wantsSelf || facts.wantsAllies || facts.wantsEnemies || facts.wantsNeutrals ||
		facts.wantsSamePlayer;
	if (!restricted)
		return true;
	return (facts.wantsSelf && facts.isSelf) || (facts.wantsAllies && facts.isAlly) ||
		(facts.wantsEnemies && facts.isEnemy) || (facts.wantsNeutrals && facts.isNeutral) ||
		(facts.wantsSamePlayer && facts.isSamePlayer);
}

inline bool filterMatches(const FilterFacts& facts)
{
	if (!relationshipMatches(facts))
		return false;
	if (facts.includedByName)
		return true;
	if (facts.excludedByName || facts.excludedByKind)
		return false;
	if (facts.ruleAll)
		return true;
	if (facts.hasIncludedKinds || facts.hasIncludedNames)
		return facts.includedByKind;
	return !facts.ruleNone;
}

struct FilterRules
{
	bool restricted;
	bool ruleAll;
	bool ruleNone;
	bool hasIncludedKinds;
	bool hasIncludedNames;
};

inline bool damageScalarRequiresAllIncludedKinds(bool ruleNone, bool ruleAny)
{
	return ruleNone && !ruleAny;
}

inline bool damageScalarMatchesIncludedKinds(bool ruleNone, bool ruleAny, bool hasIncludedKinds,
	bool matchesAllKinds, bool matchesAnyKind)
{
	if (!hasIncludedKinds)
		return false;
	return damageScalarRequiresAllIncludedKinds(ruleNone, ruleAny) ? matchesAllKinds : matchesAnyKind;
}

inline bool usesPreFireAimPosition(bool hasProjectileNuggets, bool noVictimNeeded, bool canBeDodged,
	float hitPassengerPercentage, unsigned int preAttackDelayFrames, bool hasVictim, bool victimIsStructure)
{
	return hasProjectileNuggets && noVictimNeeded && !canBeDodged && hitPassengerPercentage <= 0.0f &&
		preAttackDelayFrames > 0 && hasVictim && !victimIsStructure;
}

inline bool matchesPreFireAimTarget(bool hasStoredAim, unsigned int storedTargetId, unsigned int targetId)
{
	return hasStoredAim && storedTargetId != 0 && storedTargetId == targetId;
}

inline unsigned int damageNuggetDelayFrames(unsigned int parsedDelayFrames, bool meleeWeapon,
	bool damageNugget, bool delayAboveOneMs)
{
	if (meleeWeapon && damageNugget && delayAboveOneMs && parsedDelayFrames > 0)
		return parsedDelayFrames + 1;
	return parsedDelayFrames;
}

template <typename Relationship, typename IncludedByName, typename IncludedByKind, typename Excluded>
inline bool filterMatchesLazily(const FilterRules& rules, Relationship relationship, IncludedByName includedByName,
	IncludedByKind includedByKind, Excluded excluded)
{
	if (rules.restricted && !relationship())
		return false;
	if (rules.hasIncludedNames && includedByName())
		return true;
	if (!rules.ruleAll && ((rules.hasIncludedKinds || rules.hasIncludedNames) ? !includedByKind() : rules.ruleNone))
		return false;
	return !excluded();
}

inline bool upgradeGateOpen(bool hasRequiredNames, bool anyRequiredPresent, bool anyForbiddenPresent)
{
	if (anyForbiddenPresent)
		return false;
	return !hasRequiredNames || anyRequiredPresent;
}

inline bool creditsLauncher(bool projectileKind, bool flying)
{
	return projectileKind || flying;
}

inline bool isFullArc(float arcDegrees)
{
	return arcDegrees <= 0.0f || arcDegrees >= 360.0f;
}

inline bool withinArc(float facingX, float facingY, float dx, float dy, float cosHalfArc, bool fullArc, bool inverted)
{
	bool inside = true;
	if (!fullArc)
	{
		const float facingLengthSqr = facingX * facingX + facingY * facingY;
		const float deltaLengthSqr = dx * dx + dy * dy;
		if (facingLengthSqr > 0.0f && deltaLengthSqr > 0.0f)
		{
			const float dot = facingX * dx + facingY * dy;
			inside = dot >= cosHalfArc * std::sqrt(facingLengthSqr * deltaLengthSqr);
		}
	}
	return inverted ? !inside : inside;
}

struct ArcSpec
{
	float cosHalfArc;
	bool fullArc;
	bool inverted;
};

inline bool facesWithinAllArcs(float facingX, float facingY, float dx, float dy, const std::vector<ArcSpec>& arcs)
{
	for (const ArcSpec& arc : arcs)
	{
		if (!withinArc(facingX, facingY, dx, dy, arc.cosHalfArc, arc.fullArc, arc.inverted))
			return false;
	}
	return true;
}

template<class Nuggets>
inline bool missesEveryForwardArc(float facingX, float facingY, float dx, float dy, const Nuggets& nuggets)
{
	bool hasDamage = false;
	for (const auto& nugget : nuggets)
	{
		if (!nugget.dealsDamage())
			continue;
		if (nugget.m_radius <= 0.0f || isFullArc(nugget.m_damageArc) || nugget.m_damageArcInverted ||
			withinArc(facingX, facingY, dx, dy, nugget.m_cosHalfDamageArc, false, false))
			return false;
		hasDamage = true;
	}
	return hasDamage;
}

inline bool rotatesWithoutMoving(float turnPivotOffset, float minTurnSpeed)
{
	return turnPivotOffset == 0.0f && minTurnSpeed <= 0.0f;
}

template<typename Name, typename Equal>
inline bool includesName(const Name& target, const std::vector<Name>& equivalents, const Name& token,
	Equal equal)
{
	if (equal(target, token))
		return true;
	for (const Name& equivalent : equivalents)
		if (equal(equivalent, token))
			return true;
	return false;
}

template<typename Name, typename Equal>
inline bool includesTarget(bool damageScalar, const Name& target, const std::vector<Name>& equivalents,
	const std::vector<Name>& listedBy, const Name& token, Equal equal)
{
	if (includesName(target, equivalents, token, equal))
		return true;
	if (damageScalar)
		return false;
	for (const Name& lister : listedBy)
		if (equal(lister, token))
			return true;
	return false;
}

template<typename Name, typename Equal>
inline bool excludesName(bool damageScalar, const Name& target, const std::vector<Name>& equivalents, const Name& token,
	Equal equal)
{
	return damageScalar ? includesName(target, equivalents, token, equal) : equal(target, token);
}

template<typename Name, typename Equal, typename ExcludedByKind>
inline bool includedByNames(bool damageScalar, const Name& target, const std::vector<Name>& equivalents,
	const std::vector<Name>& listedBy, const std::vector<Name>& included, const std::vector<Name>& excluded, Equal equal,
	ExcludedByKind excludedByKind)
{
	const auto namesTarget = [&](const Name& token) { return equal(target, token); };
	if (std::any_of(included.begin(), included.end(), namesTarget))
		return true;
	const bool linked = std::any_of(included.begin(), included.end(), [&](const Name& token)
	{
		return includesTarget(damageScalar, target, equivalents, listedBy, token, equal);
	});
	return linked && (damageScalar ||
		(std::none_of(excluded.begin(), excluded.end(), namesTarget) && !excludedByKind()));
}

template<class Scalars, class Matches>
inline float firstScalar(const Scalars& scalars, Matches matches)
{
	for (const auto& scalar : scalars)
		if (matches(scalar))
			return scalar.m_scalar;
	return 1.0f;
}

inline std::vector<unsigned int> dotTickOffsets(unsigned int delayFrames, unsigned int intervalFrames, unsigned int durationFrames)
{
	std::vector<unsigned int> ticks;
	if (intervalFrames == 0 || durationFrames == 0)
	{
		ticks.push_back(delayFrames);
		return ticks;
	}
	for (unsigned int elapsed = 0; elapsed <= durationFrames; elapsed += intervalFrames)
		ticks.push_back(delayFrames + elapsed);
	return ticks;
}

constexpr float UNSET_DAMAGE_LIMIT = -1.0f;

inline float taperedDamage(float damage, float taperOff, float minRadius, float radius, float distance)
{
	if (taperOff == UNSET_DAMAGE_LIMIT || radius <= minRadius)
		return damage;
	const float clamped = distance < minRadius ? minRadius : (distance > radius ? radius : distance);
	return damage - (damage - taperOff) * ((clamped - minRadius) / (radius - minRadius));
}

inline bool dotReplaces(float newFramesLeft, float newAmount, float oldFramesLeft, float oldAmount)
{
	return oldFramesLeft * oldAmount < newFramesLeft * newAmount;
}

inline bool aboveDamageHeightLimit(float limit, float heightAboveTerrain)
{
	return limit != UNSET_DAMAGE_LIMIT && heightAboveTerrain > limit;
}

inline bool insideMinimumRadius(float minRadius, float distanceSquared)
{
	return minRadius > 0.0f && distanceSquared < minRadius * minRadius;
}

inline float clampProjectileSpeed(float speed, float maxSpeed)
{
	return maxSpeed > 0.0f && speed > maxSpeed ? maxSpeed : speed;
}

inline bool needsHitRoll(float hitPercentage)
{
	return hitPercentage < 100.0f;
}

inline bool rollHits(int rollFrom0To99, float hitPercentage)
{
	return static_cast<float>(rollFrom0To99) < hitPercentage;
}

constexpr float MODIFIER_NUGGET_MIN_SCAN_RADIUS = 1.0f;

inline float modifierNuggetScanRadius(float radius, bool atObject)
{
	if (atObject)
		return radius > 0.0f ? radius : 0.0f;
	return radius > MODIFIER_NUGGET_MIN_SCAN_RADIUS ? radius : MODIFIER_NUGGET_MIN_SCAN_RADIUS;
}

inline bool shouldOrderNuggetSlaves(bool hasVictim, bool hasPosition, bool targetAtSource)
{
	return hasVictim || (hasPosition && !targetAtSource);
}

struct PreFireAimShot
{
	unsigned int observerTargetId;
	unsigned int lastShotTargetId;
	unsigned int projectileVictimId;
	bool appliesInfantryScatter;
	float aimZ;
};

inline PreFireAimShot resolvePreFireAimShot(bool hasPreFireAimPos, unsigned int targetId,
	bool nuggetHit, bool targetIsInfantry, float storedGroundZ)
{
	return {
		targetId,
		targetId,
		hasPreFireAimPos ? 0u : (nuggetHit ? targetId : 0u),
		!hasPreFireAimPos && targetIsInfantry,
		storedGroundZ
	};
}

struct BowFlight
{
	bool archer;
	bool siege;
	bool objectTarget;
	bool carried;
	bool bouncing;
	bool crushStyle;
};

inline bool ordinaryBowFlight(const BowFlight& flight)
{
	return flight.archer && !flight.siege && !flight.carried &&
		!flight.bouncing && !flight.crushStyle;
}

inline bool skipsBowLaunchPoint(const BowFlight& flight)
{
	return flight.objectTarget && ordinaryBowFlight(flight);
}

struct ScatteredFlight
{
	bool siege;
	bool objectTarget;
	bool carried;
	bool bouncing;
	bool crushStyle;
	bool thrownRock;
};

struct ArrowWarhead
{
	bool hasDamage = false;
	bool allDirect = true;

	void addDamage(float radius, bool arrowKind)
	{
		hasDamage = true;
		allDirect = allDirect && radius == 0.0f && arrowKind;
	}

	bool qualifies() const
	{
		return hasDamage && allDirect;
	}
};

struct ArrowBounds
{
	struct Point { float x, y, z; };
	float major, minor, bottom, top;
	bool round;
	bool sphere = false;

	bool intersectsAt(Point from, Point to, Point center, float c, float s) const
	{
		const auto local = [&](Point point) {
			const float x = point.x - center.x;
			const float y = point.y - center.y;
			return Point{x * c + y * s, y * c - x * s, point.z - center.z};
		};
		return intersects(local(from), local(to));
	}

	bool intersects(Point from, Point to) const
	{
		float enter = 0.0f;
		float leave = 1.0f;
		const auto clip = [&](float origin, float delta, float low, float high) {
			if (delta == 0.0f)
				return origin >= low && origin <= high;
			float a = (low - origin) / delta;
			float b = (high - origin) / delta;
			if (a > b)
				std::swap(a, b);
			enter = std::max(enter, a);
			leave = std::min(leave, b);
			return enter <= leave;
		};
		const float dx = to.x - from.x;
		const float dy = to.y - from.y;
		const float dz = to.z - from.z;
		if (!sphere && !clip(from.z, dz, bottom, top))
			return false;
		if (!round)
			return clip(from.x, dx, -major, major) && clip(from.y, dy, -minor, minor);
		const float length2 = dx * dx + dy * dy + (sphere ? dz * dz : 0.0f);
		const float dot = from.x * dx + from.y * dy + (sphere ? from.z * dz : 0.0f);
		const float t = length2 > 0.0f ? std::clamp(-dot / length2, enter, leave) : enter;
		const float x = from.x + t * dx;
		const float y = from.y + t * dy;
		const float z = sphere ? from.z + t * dz : 0.0f;
		return x * x + y * y + z * z <= major * major;
	}
};

template<typename Point>
inline Point arrowTravelPoint(unsigned count, const Point& sample, const Point& destination)
{
	return count == 1 ? destination : sample;
}

inline bool scatteredArrowContact(const ScatteredFlight& flight, bool arrowWarhead, bool collisionAllowed, bool intersects)
{
	return !flight.siege && !flight.objectTarget && !flight.carried && !flight.bouncing &&
		!flight.crushStyle && !flight.thrownRock && arrowWarhead && collisionAllowed && intersects;
}

struct LandingShot
{
	bool strayBodyFound;
	bool pierceDamage;
	float radius;
};

inline bool strikesBodyAtLandingSpot(const LandingShot& shot)
{
	return shot.strayBodyFound && shot.pierceDamage && shot.radius <= 0.0f;
}

inline bool nearerCoveringBody(float centreDistanceSquared, float bodyRadius, float nearestSoFarSquared)
{
	return centreDistanceSquared <= bodyRadius * bodyRadius && centreDistanceSquared < nearestSoFarSquared;
}

struct MissedShotSpread
{
	float nearest;
	float farthest;
	float firstBearing;
	float lastBearing;
};

inline MissedShotSpread missedShotSpread(float targetRadius, float scatterRadius, float bearingToShooter)
{
	constexpr float CLEARANCE = 5.0f;
	constexpr float QUARTER_TURN = 1.57079633f;
	return {std::min(targetRadius + CLEARANCE, scatterRadius), scatterRadius,
		bearingToShooter - QUARTER_TURN, bearingToShooter + QUARTER_TURN};
}

inline float missedShotDistance(const MissedShotSpread& spread, float fraction)
{
	return spread.nearest + fraction * (spread.farthest - spread.nearest);
}

inline unsigned int initialFlightPathStep(bool skipLaunchPoint, unsigned int pathPointCount)
{
	return skipLaunchPoint && pathPointCount >= 2u ? 1u : 0u;
}

inline unsigned int flightFramesToDetonation(unsigned int pathPointCount, bool skipLaunchPoint)
{
	const unsigned int start = initialFlightPathStep(skipLaunchPoint, pathPointCount);
	return pathPointCount > start ? pathPointCount - start : 0u;
}
}
