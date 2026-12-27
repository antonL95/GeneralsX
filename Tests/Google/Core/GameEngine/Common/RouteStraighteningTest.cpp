#include "GameLogic/BlockRoute.h"
#include "GameLogic/RouteStraightening.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

using namespace RouteFixtures;

namespace
{
std::vector<RouteGrid::Cell> keptOf(const Lane& lane)
{
	const Map map(lane);
	std::vector<RouteGrid::Cell> kept;
	RouteStraightening::keptCells(map, {lane.body, lane.horde}, expand(lane.corners), kept);
	return kept;
}
}

TEST(RouteStraightening, KeepsTheLastCellBeforeALineHitsAWallOrPinchedCell)
{
	EXPECT_EQ(keptOf(straightSingle0), straightSingle0.kept);
	EXPECT_EQ(keptOf(straightSingle1), straightSingle1.kept);
}

TEST(RouteStraightening, LetsALargeBodyLineFailOnlyOnSolidCells)
{
	EXPECT_EQ(keptOf(straightHorde0), straightHorde0.kept);
	EXPECT_EQ(keptOf(straightHorde1), straightHorde1.kept);
}

TEST(RouteStraightening, BreaksASingleUnitsLineAtAStandingOwnHordeOnly)
{
	Lane lane = inBlockDiagonal;
	const std::vector<RouteGrid::Cell> path = expand(lane.corners);
	const RouteGrid::Cell middle = path[path.size() / 2];
	EXPECT_TRUE(keptOf(lane).empty());
	lane.own = {{middle.x, middle.y, middle.x, middle.y}};
	EXPECT_FALSE(keptOf(lane).empty());
	lane.horde = true;
	lane.body = {1, true};
	EXPECT_TRUE(keptOf(lane).empty());
}

TEST(RouteStraightening, BreaksAHordeLineWhereItsBodyTouchesAStandingEnemy)
{
	const Lane lane = {{1, true}, true, {170, 200}, {250, 200}, {248, 200},
		{},
		{},
		{},
		{{210, 200, 211, 201}},
		{},
		{{170, 200}, {208, 200}, {208, 199}, {209, 198}, {246, 198}, {248, 200}},
		{}};
	const std::vector<RouteGrid::Cell> original = {{222, 198}};
	EXPECT_EQ(keptOf(lane), original);
}

namespace
{
Box unitAt(RouteGrid::Cell cell)
{
	return {cell.x - 1, cell.y - 1, cell.x, cell.y};
}

Lane amongSoldiers(RouteGrid::Cell start, RouteGrid::Cell goal)
{
	Lane lane = {{1, false}, false, start, goal, goal, {}, {}, {}, {}, {}, {}, {}};
	lane.idle = {unitAt({start.x + 2, start.y}), unitAt({start.x - 2, start.y}), unitAt({start.x, start.y + 2})};
	return lane;
}

std::vector<RouteGrid::Cell> searchedKept(const Lane& lane)
{
	const Map map(lane);
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	std::vector<RouteGrid::Cell> kept;
	const CellRoute::Mover mover = {lane.body, lane.horde};
	RouteStraightening::keptCells(map, mover,
		cells.find(map, mover, lane.start, lane.end, blocks.find(map, lane.start, lane.ordered, lane.end)), kept);
	return kept;
}

struct RecordedLane
{
	RouteGrid::Cell start;
	RouteGrid::Cell goal;
	RouteGrid::Cell turn;
};

constexpr RecordedLane BOROMIR_LANES[] = {
	{{165, 35}, {215, 55}, {195, 35}},
	{{295, 35}, {245, 55}, {269, 35}},
	{{255, 95}, {235, 145}, {255, 125}},
	{{215, 155}, {165, 135}, {210, 151}}};
}

TEST(RouteStraightening, HeroBetweenIdleSoldiersTurnsWhereTheRecordedOneDid)
{
	for (const RecordedLane& recorded : BOROMIR_LANES)
	{
		const std::vector<RouteGrid::Cell> kept = searchedKept(amongSoldiers(recorded.start, recorded.goal));
		ASSERT_EQ(kept.size(), 1u) << recorded.start.x;
		EXPECT_LE(RouteGrid::chebyshev(kept.front(), recorded.turn), 1) << kept.front().x << ' ' << kept.front().y;
	}
}

TEST(RouteStraightening, HeroWalksStraightOnceTheSoldiersHaveAnOrder)
{
	for (const RecordedLane& recorded : BOROMIR_LANES)
	{
		Lane lane = amongSoldiers(recorded.start, recorded.goal);
		lane.idle.clear();
		EXPECT_TRUE(searchedKept(lane).empty());
	}
}

TEST(RouteStraightening, HeroStartingInsideAnIdleSoldierWalksItsWholeFirstRun)
{
	Lane lane = amongSoldiers({165, 35}, {215, 55});
	lane.idle = {unitAt(lane.start)};
	const std::vector<RouteGrid::Cell> turn = {{195, 35}};
	EXPECT_EQ(searchedKept(lane), turn);
}

TEST(RouteStraightening, IdleSoldiersBlockEveryLineAfterTheFirstRun)
{
	Lane lane = {{1, false}, false, {100, 100}, {150, 150}, {150, 150}, {}, {}, {}, {}, {},
		{{100, 100}, {120, 100}, {120, 130}, {150, 130}}, {}};
	lane.solid = {{110, 101, 119, 140}};
	lane.idle = {unitAt({120, 110})};
	const std::vector<RouteGrid::Cell> kept = keptOf(lane);
	ASSERT_GE(kept.size(), 2u);
	EXPECT_EQ(kept[0], (RouteGrid::Cell{120, 100}));
	EXPECT_EQ(kept[1], (RouteGrid::Cell{120, 108}));
}

TEST(RouteStraightening, FirstRunStillStopsAtWallsPinchedCellsAndStandingHordes)
{
	for (std::vector<Box> Lane::* hindrance : {&Lane::solid, &Lane::pinched, &Lane::own})
	{
		Lane lane = amongSoldiers({165, 35}, {215, 55});
		lane.corners = {{165, 35}, {195, 35}, {215, 55}};
		lane.*hindrance = {{180, 35, 180, 35}};
		const std::vector<RouteGrid::Cell> kept = keptOf(lane);
		ASSERT_FALSE(kept.empty());
		EXPECT_EQ(kept.front(), (RouteGrid::Cell{179, 35}));
		lane.*hindrance = {{165, 35, 165, 35}};
		EXPECT_EQ(keptOf(lane).front(), (RouteGrid::Cell{166, 35}));
	}
}

TEST(RouteStraightening, IdleSoldiersDoNotTurnHordesOrLargeBodies)
{
	for (const auto& [body, horde] : {std::pair{PathfindReachRules::Footprint{1, true}, true},
		std::pair{PathfindReachRules::Footprint{2, true}, false}, std::pair{PathfindReachRules::Footprint{1, true}, false}})
	{
		Lane lane = amongSoldiers({165, 35}, {215, 55});
		lane.body = body;
		lane.horde = horde;
		Lane free = lane;
		free.idle.clear();
		EXPECT_EQ(searchedKept(lane), searchedKept(free));
	}
}
