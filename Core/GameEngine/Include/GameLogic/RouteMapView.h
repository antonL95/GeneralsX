#pragma once

#include "GameLogic/RouteGrid.h"

#include <cstdint>
#include <optional>
#include <vector>

namespace RouteMapView
{
struct Traveller
{
	PathfindReachRules::Footprint body;
	bool horde;
	bool walksGroundOnly;
	bool flies;
	bool climbsWalls;
	bool startsOnGround;
	bool goalOnGround;
	bool startsInObstacle;
	bool bridgesStanding;
};

inline std::optional<PathfindReachRules::Footprint> searchedBody(const PathfindReachRules::Footprint& body, bool horde)
{
	if (horde)
		return PathfindReachRules::Footprint{1, true};
	const bool measured = body.radius == 1 || (body.radius == 2 && body.centered);
	return measured ? std::optional(body) : std::nullopt;
}

inline bool hordeStands(bool waitingForPath, bool moving)
{
	return !waitingForPath && !moving;
}

struct Bystander
{
	bool sameOwner;
	bool inHorde;
	bool idle;
	bool waitingForPath;
	bool moving;
};

inline bool holdsAsIdleSingle(const Bystander& unit)
{
	return unit.sameOwner && !unit.inHorde && unit.idle && hordeStands(unit.waitingForPath, unit.moving);
}

template<class Unit, class StandsHere, class Holds>
bool idleUnitOnCell(Unit position, Unit goal, StandsHere standsHere, Holds holds)
{
	return holds(position) || (goal != position && holds(goal) && standsHere(goal));
}

inline bool standsOn(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, RouteGrid::Cell at)
{
	const int above = body.radius + (body.centered ? 1 : 0);
	return at.x >= center.x - body.radius && at.x < center.x + above &&
		at.y >= center.y - body.radius && at.y < center.y + above;
}

inline bool enemyHolds(bool atRest, bool inHorde, bool targeted)
{
	return !targeted && (atRest || inHorde);
}

inline bool answersWithSearchedWay(bool found, bool gaveUp, bool forWalker)
{
	return found && (forWalker || !gaveUp);
}

inline bool asksAgainAfterShortWay(bool cutShort, bool computerPlayer, bool hasTarget)
{
	return cutShort && computerPlayer && !hasTarget;
}

struct AdvanceStep
{
	int attempts;
	bool givesUp;
	bool blocksAdvance;
};

inline AdvanceStep advanceStep(int attempts, int limit, bool startsOver, bool plannerOrder, bool afterShortWay)
{
	const int counted = startsOver ? 0 : attempts;
	if (counted >= limit)
		return {counted, true, plannerOrder && !afterShortWay};
	return {counted + 1, false, false};
}

inline bool takesRouteSearch(const Traveller& traveller)
{
	return traveller.walksGroundOnly && !traveller.flies && !traveller.climbsWalls && traveller.startsOnGround &&
		traveller.goalOnGround && !traveller.startsInObstacle && !traveller.bridgesStanding &&
		searchedBody(traveller.body, traveller.horde).has_value();
}

struct Cache
{
	std::vector<std::uint32_t> cells;
	std::uint32_t search = 0;
};

template<class Source>
class View
{
public:
	View(const Source& source, Cache& cache) : m_source(source), m_cache(cache)
	{
		m_cache.cells.resize(static_cast<std::size_t>(source.width()) * source.height());
		m_cache.search += 1u << kFlagBits;
		if (m_cache.search == 0)
		{
			std::fill(m_cache.cells.begin(), m_cache.cells.end(), 0);
			m_cache.search = 1u << kFlagBits;
		}
	}

	int width() const { return m_source.width(); }
	int height() const { return m_source.height(); }
	bool solid(RouteGrid::Cell cell) const
	{
		return remembered(cell, Question::Solid, [&] { return m_source.closed(cell); });
	}

	bool ownHorde(RouteGrid::Cell cell) const
	{
		return remembered(cell, Question::OwnHorde, [&] { return m_source.ownHorde(cell); });
	}

	bool ownIdleSingle(RouteGrid::Cell cell) const
	{
		return remembered(cell, Question::OwnIdleSingle, [&] { return m_source.ownIdleSingle(cell); });
	}

	bool enemy(RouteGrid::Cell cell) const
	{
		return remembered(cell, Question::Enemy, [&] { return m_source.enemy(cell); });
	}

	bool pinched(RouteGrid::Cell cell) const
	{
		return remembered(cell, Question::Pinched, [&] { return narrowOrByObstacle(cell); });
	}

	template<class Scan>
	bool rememberSolidUnderBody(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, Scan scan) const
	{
		return rememberedForBody(body, center, Question::SolidUnderBody, scan);
	}

	template<class Scan>
	bool rememberEnemyUnderBody(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, Scan scan) const
	{
		return rememberedForBody(body, center, Question::EnemyUnderBody, scan);
	}

private:
	enum class Question { Pinched, Solid, OwnHorde, OwnIdleSingle, Enemy, SolidUnderBody, EnemyUnderBody, Count };

	static constexpr int kFlagBits = 2 * static_cast<int>(Question::Count);
	static constexpr std::uint32_t kFlagMask = (1u << kFlagBits) - 1;

	template<class Answer>
	bool remembered(RouteGrid::Cell cell, Question question, Answer answer) const
	{
		std::uint32_t& known = m_cache.cells[static_cast<std::size_t>(cell.y) * width() + cell.x];
		if ((known & ~kFlagMask) != m_cache.search)
			known = m_cache.search;
		const std::uint32_t asked = 1u << (2 * static_cast<int>(question));
		const std::uint32_t yes = asked << 1;
		if (!(known & asked))
		{
			const bool found = answer();
			known |= asked | (found ? yes : 0u);
		}
		return known & yes;
	}

	template<class Scan>
	bool rememberedForBody(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, Question question,
		Scan scan) const
	{
		if (!m_body)
			m_body = body;
		if (m_body->radius != body.radius || m_body->centered != body.centered || !RouteGrid::inBounds(*this, center))
			return scan();
		return remembered(center, question, scan);
	}

	bool narrowOrByObstacle(RouteGrid::Cell cell) const
	{
		if (solid(cell))
			return false;
		int open = 0;
		int openSides = 0;
		bool byObstacle = false;
		for (int dy = -1; dy <= 1; ++dy)
			for (int dx = -1; dx <= 1; ++dx)
			{
				const RouteGrid::Cell near{cell.x + dx, cell.y + dy};
				if ((dx == 0 && dy == 0) || !RouteGrid::inBounds(m_source, near))
					continue;
				const bool side = dx == 0 || dy == 0;
				if (!solid(near))
				{
					++open;
					openSides += side;
				}
				else if (side && m_source.obstacle(near))
					byObstacle = true;
			}
		return openSides < 2 || open < 4 || byObstacle;
	}

	const Source& m_source;
	Cache& m_cache;
	mutable std::optional<PathfindReachRules::Footprint> m_body;
};

template<class Map>
bool takesFiringSearch(const Map& map, RouteGrid::Cell victim, RouteGrid::Cell entry, bool victimIsBuilding)
{
	return (victimIsBuilding || !map.solid(victim)) && RouteGrid::inBounds(map, entry);
}
}
