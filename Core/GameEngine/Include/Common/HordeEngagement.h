#pragma once

#include "Common/ApproachTarget.h"

#include <algorithm>

struct HordeEngagement
{
	int target = -1;
	float x = 0.0f;
	float y = 0.0f;

	bool remainsStationary(int id, float currentX, float currentY)
	{
		if (target != id || x != currentX || y != currentY)
		{
			*this = {};
			return false;
		}
		return true;
	}
};

enum class IdleBowAction { Normal, Wait, Fire, Approach };

struct HordeBowOrder
{
	bool eligible = false;
	unsigned requestFrame = 0;
	float x = 0;
	float y = 0;

	void accept(bool moving, unsigned start, unsigned frame, float targetX, float targetY)
	{
		eligible = !moving || start == frame;
		request(frame, targetX, targetY);
	}

	void request(unsigned frame, float targetX, float targetY)
	{
		requestFrame = frame;
		x = targetX;
		y = targetY;
	}

	bool shouldRepath(unsigned frame, float fromX, float fromY, float targetX, float targetY) const
	{
		constexpr unsigned checkInterval = 5;
		return eligible && frame > requestFrame && (frame - requestFrame) % checkInterval == 0 &&
			ApproachTarget::moved(targetX - x, targetY - y, targetX - fromX, targetY - fromY);
	}

	bool keepLeg(bool walking, bool moving) const
	{
		return eligible && walking && moving;
	}

	template<typename Transfer>
	void xfer(Transfer* transfer)
	{
		transfer->xferBool(&eligible);
		transfer->xferUnsignedInt(&requestFrame);
		transfer->xferReal(&x);
		transfer->xferReal(&y);
	}
};

struct HordeOrderHistory
{
	bool ordered = false;

	void accept(bool external, bool moveOrAttackOrGuard)
	{
		ordered |= external && moveOrAttackOrGuard;
	}

	template<typename Transfer>
	void xfer(Transfer* transfer)
	{
		transfer->xferBool(&ordered);
	}
};

struct HordeAttackRanks
{
	bool melee = false;
	bool ranged = false;

	void addWeapon(bool isMelee)
	{
		melee |= isMelee;
		ranged |= !isMelee;
	}

	bool usesMeleeRelease(bool hasStoppingRanks) const
	{
		return melee && !(ranged && hasStoppingRanks);
	}

	IdleBowAction idleBowAction(bool idleScan, bool human, bool battle, bool rangedFinder, bool inRange, bool ordered = false) const
	{
		if (!idleScan || !human || !battle || !rangedFinder || !ranged || melee)
			return IdleBowAction::Normal;
		if (ordered)
			return IdleBowAction::Approach;
		return inRange ? IdleBowAction::Fire : IdleBowAction::Wait;
	}

	float attackMoveRadius(float finderRange, float anchorRadius) const
	{
		return ranged && !melee && finderRange > 0.0f ? finderRange + anchorRadius : 0.0f;
	}

	bool engageAtRange(bool rangedFinder, bool inRange) const
	{
		return melee && rangedFinder && inRange;
	}

	template<typename Bodies, typename Seen, typename Reaches>
	static bool bodySupplies(const Bodies& bodies, Seen seen, Reaches reaches)
	{
		return std::any_of(bodies.begin(), bodies.end(), [&](const auto& body) { return seen(body) && reaches(body); });
	}

	static bool haltsAtBox(bool cavalry, bool humanOwned)
	{
		return !cavalry || humanOwned;
	}

	static bool targetGotAway(float centreDistanceSquared, float finderRange)
	{
		constexpr float keptBeyondFinder = 115.0f;
		const float reach = finderRange + keptBeyondFinder;
		return centreDistanceSquared > reach * reach;
	}

	static bool assignTarget(bool mixedRanged, bool memberMelee, bool structure)
	{
		return !(mixedRanged && memberMelee && structure);
	}
};

template<typename Unit>
struct HordeAttackMoveSearch
{
	explicit HordeAttackMoveSearch(float radius) : radius(radius) {}

	void consider(Unit* candidate, float distanceSquared, bool building = false, float bodyRadius = 0.0f)
	{
		const float reach = radius + bodyRadius;
		if (distanceSquared > reach * reach || (target && !targetIsBuilding && building))
			return;
		if (target && targetIsBuilding == building && distanceSquared >= bestDistanceSquared)
			return;
		target = candidate;
		targetIsBuilding = building;
		bestDistanceSquared = distanceSquared;
	}

	Unit* target = nullptr;

private:
	float radius;
	float bestDistanceSquared = 0.0f;
	bool targetIsBuilding = false;
};
