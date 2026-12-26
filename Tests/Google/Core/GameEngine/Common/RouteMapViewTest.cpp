#include "GameLogic/RouteMapView.h"

#include <gtest/gtest.h>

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
};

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
