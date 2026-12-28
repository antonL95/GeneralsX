#pragma once

#include "GameLogic/CellReach.h"

namespace HordeMelee
{
struct Overlap
{
	int count = 0;
	bool blocked = false;

	void addOwner(bool container, bool immobile)
	{
		if (container)
			return;
		++count;
		blocked |= immobile;
	}

	bool allows(int current) const
	{
		return !blocked && (count == 0 || count < current);
	}
};

template<class Lookup>
Overlap inspect(const CellReach::Footprint& area, int dx, int dy, Lookup lookup)
{
	Overlap result;
	const int end = area.radius + area.centered;
	for (int x = -area.radius; x < end; ++x)
		for (int y = -area.radius; y < end; ++y)
		{
			const Overlap cell = lookup(area.x + dx + x, area.y + dy + y);
			result.count += cell.count;
			result.blocked |= cell.blocked;
		}
	return result;
}

template<class Point, class SquareRoot>
bool angleRejectsStep(const Point& member, const Point& candidate, const Point& target, float targetRadius,
	bool targetIsStructure, float limitCos, SquareRoot squareRoot)
{
	if (targetIsStructure)
		return false;
	float umx = member.x - target.x;
	float umy = member.y - target.y;
	const float umLenSq = umx * umx + umy * umy;
	if (!(umLenSq > 0.0f))
		return false;
	const float invUm = 1.0f / squareRoot(umLenSq);
	umx *= invUm;
	umy *= invUm;
	const float tcx = member.x - candidate.x;
	const float tcy = member.y - candidate.y;
	const float px = tcy;
	const float py = -tcx;
	const float pLenSq = px * px + py * py;
	if (!(pLenSq > 0.0f))
		return false;
	const float scale = targetRadius / squareRoot(pLenSq);
	const float v1x = tcx + px * scale;
	const float v1y = tcy + py * scale;
	const float v2x = tcx - px * scale;
	const float v2y = tcy - py * scale;
	const float v1LenSq = v1x * v1x + v1y * v1y;
	const float v2LenSq = v2x * v2x + v2y * v2y;
	const float dot1 = v1LenSq > 0.0f ? (v1x * umx + v1y * umy) / squareRoot(v1LenSq) : 1.0f;
	const float dot2 = v2LenSq > 0.0f ? (v2x * umx + v2y * umy) / squareRoot(v2LenSq) : 1.0f;
	return dot1 < limitCos && dot2 < limitCos;
}

struct Choice
{
	explicit Choice(const CellReach::Footprint& origin) : x(origin.x), y(origin.y), start(origin) {}

	template<class Position>
	const Position& goal(const Position& current, const Position& selected) const
	{
		return score > 0.0f ? selected : current;
	}

	bool consider(int dx, int dy, float candidate)
	{
		if (!(candidate > score))
			return false;
		x = start.x + dx;
		y = start.y + dy;
		score = candidate;
		return true;
	}

	int x;
	int y;
	float score = 0.0f;
	CellReach::Footprint start;
};

struct VisitedCell
{
	int x;
	int y;
	unsigned int frame;
};

inline constexpr unsigned int CELL_MEMORY_FRAMES = 4;

template<class History>
void rememberCell(History& history, const VisitedCell& cell)
{
	while (!history.empty() && cell.frame - history.front().frame > CELL_MEMORY_FRAMES)
		history.pop_front();
	history.push_back(cell);
}

template<class History>
bool visitedRecently(const History& history, int x, int y, unsigned int frame)
{
	for (const auto& cell : history)
		if (cell.x == x && cell.y == y && frame - cell.frame <= CELL_MEMORY_FRAMES)
			return true;
	return false;
}

template<class History>
void forgetUnreachedCell(History& history, const CellReach::Footprint& reached)
{
	if (!history.empty() && (history.back().x != reached.x || history.back().y != reached.y))
		history.pop_back();
}

template<class Point>
bool movesMember(const Point& from, const Point& to)
{
	return from.x != to.x || from.y != to.y;
}

template<class Point, class SquareRoot>
Point openingStep(const Point& from, const Point& to, float reach, SquareRoot squareRoot)
{
	const float x = to.x - from.x;
	const float y = to.y - from.y;
	const float distance = squareRoot(x * x + y * y);
	if (!(distance > reach))
		return to;
	const float share = reach / distance;
	Point result = to;
	result.x = from.x + x * share;
	result.y = from.y + y * share;
	return result;
}

enum class OpeningAction { Normal, Reserve, ReserveAndStep, Step };

inline constexpr OpeningAction openingAction(bool wasEngaging, bool wasOpening, bool combo)
{
	if (!wasEngaging)
		return combo ? OpeningAction::ReserveAndStep : OpeningAction::Reserve;
	return wasOpening && !combo ? OpeningAction::Step : OpeningAction::Normal;
}

inline constexpr bool picksOpeningVictim(bool rankCanAttack, OpeningAction action)
{
	return rankCanAttack || action != OpeningAction::Reserve;
}

inline constexpr bool canAttackAfterOpeningStep(OpeningAction action, bool inContact)
{
	return action == OpeningAction::Step && inContact;
}

inline constexpr bool usesPause(bool primaryMeleeWeapon, bool containHasAmoeba)
{
	return primaryMeleeWeapon && containHasAmoeba;
}

struct PauseSlot
{
	bool idle = false;
	unsigned int countdown = 0;
	bool opening = false;

	void reset(unsigned int delayUntilIdle)
	{
		idle = false;
		countdown = delayUntilIdle;
	}

	void attack(unsigned int delayUntilIdle)
	{
		reset(delayUntilIdle);
		opening = false;
	}

	void openingCommand() { opening = true; }

	void hordeLeftOut(bool updatesBefore)
	{
		if (updatesBefore && idle)
			opening = false;
	}

	bool inOpeningPause() const { return idle && opening; }

	template<class Draw>
	bool step(unsigned int delayUntilIdle, Draw draw)
	{
		if (!idle)
		{
			if (countdown == 0)
			{
				idle = true;
				countdown = draw();
			}
			else
			{
				--countdown;
				return true;
			}
		}
		if (countdown == 0)
		{
			attack(delayUntilIdle);
			return true;
		}
		--countdown;
		return false;
	}
};

inline constexpr bool orderRestartsClock(bool externalOrder, bool sameTarget, bool followsMembers)
{
	return externalOrder && sameTarget && followsMembers;
}

inline constexpr bool takesMeleeTurn(bool rankCanAttack, bool usesPause, bool attacksAlready)
{
	return rankCanAttack || (usesPause && !attacksAlready);
}

struct HeldRank
{
	bool amoebaPause = false;
	bool oneMemberType = false;
	bool bannerCarrier = false;
	bool meleeWeapon = false;
	bool standingBuilding = false;

	constexpr bool mayStrike() const
	{
		return amoebaPause && oneMemberType && !bannerCarrier && meleeWeapon && standingBuilding;
	}

	constexpr bool strikes(bool inContact) const { return mayStrike() && inContact; }
};

inline constexpr bool stepsBeforeAttack(bool memberMeleeCellApproach, bool targetIsStructure, bool canClose)
{
	return memberMeleeCellApproach || targetIsStructure || !canClose;
}

inline bool updatesBeforeHorde(unsigned int member, unsigned int horde)
{
	return member < horde;
}

inline bool hordeTakesOpeningPauseStep(bool updatesBefore, bool wasPaused, bool openingPause, bool updateStillDue)
{
	return openingPause && (updatesBefore || (!wasPaused && !updateStillDue));
}

struct OpeningWalk
{
	struct Spot
	{
		float x = 0.0f;
		float y = 0.0f;

		float distanceSquaredTo(Spot other) const
		{
			const float dx = other.x - x;
			const float dy = other.y - y;
			return dx * dx + dy * dy;
		}
	};

	bool mixedRanks = false;
	bool stepTaken = false;
	bool thrown = false;
	Spot from{};
	Spot place{};

	void takeStep(Spot start, Spot slot, bool isThrown)
	{
		stepTaken = true;
		from = start;
		place = slot;
		thrown = isThrown;
	}
};

inline bool arrivesByOpeningStep(const OpeningWalk& walk, bool orderedThisFrame, bool thrownNow, OpeningWalk::Spot now)
{
	return orderedThisFrame && walk.stepTaken && !walk.mixedRanks && !walk.thrown && !thrownNow &&
		now.distanceSquaredTo(walk.place) < walk.from.distanceSquaredTo(walk.place);
}

inline bool wakesToArrive(bool openingPause, bool tookStep, bool thrown)
{
	return openingPause && tookStep && !thrown;
}

struct OpeningArrival
{
	bool steppedThisFrame = false;
	bool idle = false;
	bool rankMayAttack = false;
	bool victimAlive = false;
	bool inContactReach = false;
};

inline bool strikesOnArrival(const OpeningArrival& arrival)
{
	return arrival.steppedThisFrame && arrival.idle && arrival.rankMayAttack && arrival.victimAlive && arrival.inContactReach;
}

inline bool leavesOpeningStepToHorde(bool calledByHorde, bool openingPause, bool updatesBefore)
{
	return !calledByHorde && openingPause && updatesBefore;
}

inline bool maySteerForHorde(bool updateRuns, bool immobile, bool movementHeld, bool waitingForWaypoint)
{
	return updateRuns && !immobile && !movementHeld && !waitingForWaypoint;
}

template<class Draw>
bool stepWithoutPause(bool openingFrame, PauseSlot& slot, unsigned int delayUntilIdle, Draw draw)
{
	if (openingFrame)
		return true;
	return slot.step(delayUntilIdle, draw);
}
}
