#include "GameLogic/BlockRoute.h"
#include "GameLogic/RouteMapView.h"
#include "GameLogic/RouteStraightening.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

#include <map>
#include <set>
#include <utility>

namespace
{
struct Ground
{
	std::set<std::pair<int, int>> cliffs;
	std::set<std::pair<int, int>> buildings;

	int width() const { return 16; }
	int height() const { return 16; }
	bool closed(RouteGrid::Cell cell) const { return cliffs.count({cell.x, cell.y}) || obstacle(cell); }
	bool obstacle(RouteGrid::Cell cell) const { return buildings.count({cell.x, cell.y}); }
	bool ownHorde(RouteGrid::Cell) const { return false; }
	bool enemy(RouteGrid::Cell) const { return false; }
	bool ownIdleSingle(RouteGrid::Cell) const { return false; }
};

struct Asked
{
	std::map<std::pair<int, int>, int> cells;

	int total() const
	{
		int sum = 0;
		for (const auto& [cell, times] : cells)
			sum += times;
		return sum;
	}
};

struct CountingLane
{
	const RouteFixtures::Map& map;
	Asked& closedAsked;
	Asked& ownAsked;
	Asked& enemyAsked;

	int width() const { return map.width(); }
	int height() const { return map.height(); }
	bool closed(RouteGrid::Cell cell) const { return count(closedAsked, cell), map.solid(cell); }
	bool obstacle(RouteGrid::Cell) const { return false; }
	bool ownHorde(RouteGrid::Cell cell) const { return count(ownAsked, cell), map.ownHorde(cell); }
	bool enemy(RouteGrid::Cell cell) const { return count(enemyAsked, cell), map.enemy(cell); }
	bool ownIdleSingle(RouteGrid::Cell cell) const { return map.ownIdleSingle(cell); }

	static void count(Asked& asked, RouteGrid::Cell cell) { ++asked.cells[{cell.x, cell.y}]; }
};

struct CountingBodies
{
	const RouteMapView::View<CountingLane>& view;
	Asked& solidScans;
	Asked& enemyScans;

	int width() const { return view.width(); }
	int height() const { return view.height(); }
	bool solid(RouteGrid::Cell cell) const { return view.solid(cell); }
	bool pinched(RouteGrid::Cell cell) const { return view.pinched(cell); }
	bool ownHorde(RouteGrid::Cell cell) const { return view.ownHorde(cell); }
	bool enemy(RouteGrid::Cell cell) const { return view.enemy(cell); }
	bool ownIdleSingle(RouteGrid::Cell cell) const { return view.ownIdleSingle(cell); }

	template<class Scan>
	bool rememberSolidUnderBody(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, Scan scan) const
	{
		return view.rememberSolidUnderBody(body, center, [&] { return CountingLane::count(solidScans, center), scan(); });
	}

	template<class Scan>
	bool rememberEnemyUnderBody(const PathfindReachRules::Footprint& body, RouteGrid::Cell center, Scan scan) const
	{
		return view.rememberEnemyUnderBody(body, center, [&] { return CountingLane::count(enemyScans, center), scan(); });
	}
};

template<class Map>
std::vector<RouteGrid::Cell> searchLane(const Map& map, const RouteFixtures::Lane& lane)
{
	const CellRoute::Mover mover = {lane.body, lane.horde};
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	std::vector<RouteGrid::Cell> kept;
	const auto& path = cells.find(map, mover, lane.start, lane.end, blocks.find(map, lane.start, lane.ordered, lane.end));
	RouteStraightening::keptCells(map, mover, path, kept);
	return path;
}

RouteMapView::Traveller walker()
{
	return {{1, false}, false, true, false, false, true, true, false, false};
}
}

TEST(RouteMapView, PinchesBesideABuildingAndNotBesideACliff)
{
	Ground ground;
	for (int y = 0; y < 16; ++y)
	{
		ground.cliffs.insert({4, y});
		ground.buildings.insert({11, y});
	}
	RouteMapView::Cache cache;
	const RouteMapView::View view(ground, cache);
	EXPECT_FALSE(view.pinched({5, 8}));
	EXPECT_TRUE(view.pinched({10, 8}));
	EXPECT_FALSE(view.pinched({8, 8}));
}

TEST(RouteMapView, PinchesANarrowCellAndForgetsItForTheNextSearch)
{
	Ground ground;
	for (int y = 0; y < 16; ++y)
	{
		ground.cliffs.insert({6, y});
		ground.cliffs.insert({8, y});
	}
	RouteMapView::Cache cache;
	EXPECT_TRUE(RouteMapView::View(ground, cache).pinched({7, 8}));
	ground.cliffs.clear();
	EXPECT_FALSE(RouteMapView::View(ground, cache).pinched({7, 8}));
}

TEST(RouteMapView, AHordeAtRestStands)
{
	EXPECT_TRUE(RouteMapView::hordeStands(false, false));
}

TEST(RouteMapView, AHordeUnderAMoveOrderDoesNotStand)
{
	EXPECT_FALSE(RouteMapView::hordeStands(true, false));
	EXPECT_FALSE(RouteMapView::hordeStands(false, true));
}

TEST(RouteMapView, AnEnemyHordeHoldsItsCellsWhileItWalks)
{
	EXPECT_TRUE(RouteMapView::enemyHolds(false, true, false));
	EXPECT_TRUE(RouteMapView::enemyHolds(true, true, false));
	EXPECT_TRUE(RouteMapView::enemyHolds(true, false, false));
	EXPECT_FALSE(RouteMapView::enemyHolds(false, false, false));
}

TEST(RouteMapView, TheMoversTargetHoldsNoCellsAgainstIt)
{
	EXPECT_FALSE(RouteMapView::enemyHolds(false, true, true));
	EXPECT_FALSE(RouteMapView::enemyHolds(true, true, true));
	EXPECT_FALSE(RouteMapView::enemyHolds(true, false, true));
}

TEST(RouteMapView, TakesAGroundWalker)
{
	EXPECT_TRUE(RouteMapView::takesRouteSearch(walker()));
}

TEST(RouteMapView, LeavesAShipToTheOldSearch)
{
	auto ship = walker();
	ship.walksGroundOnly = false;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(ship));
}

TEST(RouteMapView, LeavesAClimberToTheOldSearch)
{
	auto climber = walker();
	climber.climbsWalls = true;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(climber));
}

TEST(RouteMapView, LeavesAFlyerToTheOldSearch)
{
	auto flyer = walker();
	flyer.flies = true;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(flyer));
}

TEST(RouteMapView, LeavesAnotherLayerToTheOldSearch)
{
	auto above = walker();
	above.startsOnGround = false;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(above));
	auto upward = walker();
	upward.goalOnGround = false;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(upward));
	auto bridged = walker();
	bridged.bridgesStanding = true;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(bridged));
}

TEST(RouteMapView, LeavesAStartInsideAnObstacleToTheOldSearch)
{
	auto inside = walker();
	inside.startsInObstacle = true;
	EXPECT_FALSE(RouteMapView::takesRouteSearch(inside));
}

TEST(RouteMapView, LeavesABodyNobodyMeasuredToTheOldSearch)
{
	auto single = walker();
	single.body = {0, true};
	EXPECT_FALSE(RouteMapView::takesRouteSearch(single));
	auto wide = walker();
	wide.body = {2, false};
	EXPECT_FALSE(RouteMapView::takesRouteSearch(wide));
}

TEST(RouteMapView, GivesTheWayOfAGivenUpSearchOnlyToAWalker)
{
	EXPECT_TRUE(RouteMapView::answersWithSearchedWay(true, true, true));
	EXPECT_FALSE(RouteMapView::answersWithSearchedWay(true, true, false));
	EXPECT_TRUE(RouteMapView::answersWithSearchedWay(true, false, false));
	EXPECT_FALSE(RouteMapView::answersWithSearchedWay(false, false, true));
}

TEST(RouteMapView, AWayCutShortIsNoArrivalForAComputersAttackMove)
{
	EXPECT_TRUE(RouteMapView::asksAgainAfterShortWay(true, true, false));
	EXPECT_FALSE(RouteMapView::asksAgainAfterShortWay(false, true, false));
	EXPECT_FALSE(RouteMapView::asksAgainAfterShortWay(true, false, false));
	EXPECT_FALSE(RouteMapView::asksAgainAfterShortWay(true, true, true));
}

TEST(RouteMapView, RetriesAfterAShortWayEndAtTheAttemptLimitWithoutBlockingTheAdvance)
{
	const auto retry = RouteMapView::advanceStep(1, 2, false, true, true);
	EXPECT_EQ(retry.attempts, 2);
	EXPECT_FALSE(retry.givesUp);
	const auto last = RouteMapView::advanceStep(retry.attempts, 2, false, true, true);
	EXPECT_TRUE(last.givesUp);
	EXPECT_FALSE(last.blocksAdvance);
}

TEST(RouteMapView, ARetryThatCameNearerStartsTheCountAgain)
{
	const auto retry = RouteMapView::advanceStep(2, 2, true, true, true);
	EXPECT_EQ(retry.attempts, 1);
	EXPECT_FALSE(retry.givesUp);
}

TEST(RouteMapView, AnAdvanceThatNeverCameNearerBlocksAPlannerOrder)
{
	EXPECT_TRUE(RouteMapView::advanceStep(2, 2, false, true, false).blocksAdvance);
	EXPECT_FALSE(RouteMapView::advanceStep(2, 2, false, false, false).blocksAdvance);
	EXPECT_FALSE(RouteMapView::advanceStep(1, 2, false, true, false).givesUp);
}

TEST(RouteMapView, SearchesAHordeAsThreeByThree)
{
	const auto body = RouteMapView::searchedBody({2, true}, true);
	ASSERT_TRUE(body.has_value());
	EXPECT_EQ(body->radius, 1);
	EXPECT_TRUE(body->centered);
}

TEST(RouteMapView, AsksTheWorldOnceForEachCellOfASearch)
{
	const RouteFixtures::Lane& lane = RouteFixtures::blockTwice;
	const RouteFixtures::Map map(lane);
	Asked closed, own, enemy;
	const CountingLane source{map, closed, own, enemy};
	RouteMapView::Cache cache;
	EXPECT_FALSE(searchLane(RouteMapView::View(source, cache), lane).empty());
	EXPECT_GT(closed.total(), 0);
	EXPECT_GT(own.total(), 0);
	EXPECT_GT(enemy.total(), 0);
	EXPECT_EQ(closed.total(), static_cast<int>(closed.cells.size()));
	EXPECT_EQ(own.total(), static_cast<int>(own.cells.size()));
	EXPECT_EQ(enemy.total(), static_cast<int>(enemy.cells.size()));
	const int first = closed.total();
	searchLane(RouteMapView::View(source, cache), lane);
	EXPECT_EQ(closed.total(), 2 * first);
}

TEST(RouteMapView, ScansTheBodyOnceForEachCentreOfASearch)
{
	const RouteFixtures::Lane& lane = RouteFixtures::standingEnemyHorde;
	const RouteFixtures::Map map(lane);
	Asked closed, own, enemy, solidScans, enemyScans;
	const CountingLane source{map, closed, own, enemy};
	RouteMapView::Cache cache;
	const RouteMapView::View view(source, cache);
	const CountingBodies counted{view, solidScans, enemyScans};
	EXPECT_EQ(searchLane(counted, lane), searchLane(map, lane));
	EXPECT_GT(solidScans.total(), 0);
	EXPECT_GT(enemyScans.total(), 0);
	EXPECT_EQ(solidScans.total(), static_cast<int>(solidScans.cells.size()));
	EXPECT_EQ(enemyScans.total(), static_cast<int>(enemyScans.cells.size()));
}

TEST(RouteMapView, LooksForNoFiringCellThroughTheCellOfABuilding)
{
	const Ground ground{{}, {{8, 8}}};
	RouteMapView::Cache cache;
	const RouteMapView::View view(ground, cache);
	EXPECT_FALSE(RouteMapView::takesFiringSearch(view, {8, 8}, {4, 4}, false));
	EXPECT_TRUE(RouteMapView::takesFiringSearch(view, {9, 8}, {4, 4}, false));
	EXPECT_FALSE(RouteMapView::takesFiringSearch(view, {9, 8}, {-1, 4}, false));
}

TEST(RouteMapView, LooksForAFiringCellWhenTheVictimIsTheBuildingItself)
{
	const Ground ground{{}, {{8, 8}}};
	RouteMapView::Cache cache;
	const RouteMapView::View view(ground, cache);
	EXPECT_TRUE(RouteMapView::takesFiringSearch(view, {8, 8}, {4, 4}, true));
	EXPECT_FALSE(RouteMapView::takesFiringSearch(view, {8, 8}, {-1, 4}, true));
}

TEST(RouteMapView, OnlyAFreeSingleUnitOfTheSameOwnerWithoutAnOrderHoldsItsCells)
{
	const RouteMapView::Bystander idle = {true, false, true, false, false};
	EXPECT_TRUE(RouteMapView::holdsAsIdleSingle(idle));
	EXPECT_FALSE(RouteMapView::holdsAsIdleSingle({false, false, true, false, false}));
	EXPECT_FALSE(RouteMapView::holdsAsIdleSingle({true, true, true, false, false}));
	EXPECT_FALSE(RouteMapView::holdsAsIdleSingle({true, false, false, false, false}));
	EXPECT_FALSE(RouteMapView::holdsAsIdleSingle({true, false, true, true, false}));
	EXPECT_FALSE(RouteMapView::holdsAsIdleSingle({true, false, true, false, true}));
}

namespace
{
constexpr unsigned int NOBODY = 0, HERO = 22, SOLDIER = 28;

bool heldBySoldier(unsigned int position, unsigned int goal, bool soldierStandsHere)
{
	return RouteMapView::idleUnitOnCell(position, goal, [&](unsigned int) { return soldierStandsHere; },
		[](unsigned int unit) { return unit == SOLDIER; });
}
}

TEST(RouteMapView, SoldierPlacedOnTheHeroIsKnownOnlyByItsGoal)
{
	EXPECT_TRUE(heldBySoldier(SOLDIER, SOLDIER, true));
	EXPECT_TRUE(heldBySoldier(HERO, SOLDIER, true));
	EXPECT_FALSE(heldBySoldier(HERO, NOBODY, false));
}

TEST(RouteMapView, IdleSoldierHoldsWhereItStandsAndNotAnEmptyReservedCell)
{
	EXPECT_FALSE(heldBySoldier(NOBODY, SOLDIER, false));
	EXPECT_FALSE(heldBySoldier(HERO, SOLDIER, false));
	EXPECT_TRUE(heldBySoldier(SOLDIER, NOBODY, true));
}

TEST(RouteMapView, SmallBodyStandsOnTheFourCellsAroundItsCorner)
{
	const PathfindReachRules::Footprint small{1, false}, centered{1, true};
	EXPECT_TRUE(RouteMapView::standsOn(small, {10, 10}, {9, 9}));
	EXPECT_TRUE(RouteMapView::standsOn(small, {10, 10}, {10, 10}));
	EXPECT_FALSE(RouteMapView::standsOn(small, {10, 10}, {11, 10}));
	EXPECT_FALSE(RouteMapView::standsOn(small, {10, 10}, {10, 8}));
	EXPECT_TRUE(RouteMapView::standsOn(centered, {10, 10}, {11, 11}));
}
