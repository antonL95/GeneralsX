#pragma once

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
	float x = 0;
	float y = 0;

	void accept(bool moving, unsigned start, unsigned frame, float targetX, float targetY)
	{
		eligible = !moving || start == frame;
		x = targetX;
		y = targetY;
	}

	bool keepLeg(bool walking, bool moving) const
	{
		return eligible && walking && moving;
	}

	template<typename Transfer>
	void xfer(Transfer* transfer)
	{
		transfer->xferBool(&eligible);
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

	static bool assignTarget(bool mixedRanged, bool memberMelee, bool structure)
	{
		return !(mixedRanged && memberMelee && structure);
	}
};

template<typename Unit>
struct HordeAttackMoveSearch
{
	explicit HordeAttackMoveSearch(float radius) : radiusSquared(radius * radius) {}

	void consider(Unit* candidate, float distanceSquared, bool building = false)
	{
		if (distanceSquared > radiusSquared || (target && !targetIsBuilding && building))
			return;
		if (target && targetIsBuilding == building && distanceSquared >= bestDistanceSquared)
			return;
		target = candidate;
		targetIsBuilding = building;
		bestDistanceSquared = distanceSquared;
	}

	Unit* target = nullptr;

private:
	float radiusSquared;
	float bestDistanceSquared = 0.0f;
	bool targetIsBuilding = false;
};
