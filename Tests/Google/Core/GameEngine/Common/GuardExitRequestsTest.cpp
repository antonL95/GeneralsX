#include "GameLogic/GuardExitRequests.h"

#include <gtest/gtest.h>

namespace
{
using GuardExitRequests::Sibling;
using GuardStepAside::Cell;
using GuardStepAside::Point;
using Asked = std::vector<unsigned int>;

Sibling leaving(unsigned int id, Point place)
{
	return {id, place, true, true, false};
}

Sibling steppingAside(unsigned int id, Point place)
{
	return {id, place, true, true, true};
}

std::vector<Cell> cellsFrom(Cell first, int stepX, int stepY, int count)
{
	std::vector<Cell> cells;
	for (int i = 0; i < count; ++i)
		cells.push_back({first.x + i * stepX, first.y + i * stepY});
	return cells;
}
}

TEST(GuardExitRequestsTest, OnlyGuardsOfTheSameHallStepAsideForEachOther)
{
	EXPECT_TRUE(GuardExitRequests::areBothListed({1, 2, 3}, 1, 3));
	EXPECT_FALSE(GuardExitRequests::areBothListed({1, 2, 3}, 1, 9));
	EXPECT_FALSE(GuardExitRequests::areBothListed({1, 2, 3}, 9, 3));
	EXPECT_FALSE(GuardExitRequests::areBothListed({}, 1, 2));
}

TEST(GuardExitRequestsTest, ANewbornThatTheHallDoesNotListHasNoElderSiblings)
{
	EXPECT_EQ(GuardExitRequests::bornBefore({1, 2, 3}, 3), Asked({1, 2}));
	EXPECT_TRUE(GuardExitRequests::bornBefore({1, 2, 3}, 9).empty());
}

TEST(GuardExitRequestsTest, RemembersTheNewbornOnlyWhenAWayWasFound)
{
	using GuardExitRequests::Requesters;
	EXPECT_EQ(GuardExitRequests::requestersAfter({5, 4}, 6, true), (Requesters{6, 5}));
	EXPECT_EQ(GuardExitRequests::requestersAfter({5, 4}, 6, false), (Requesters{5, 4}));
}

TEST(GuardExitRequestsTest, TheExitLineEndsAtItsLastPoint)
{
	EXPECT_EQ(GuardExitRequests::exitLineTo({11, 11}, {{10, 11}, {11, 11}, {11, 12}}), (std::vector<Cell>{{10, 11}, {11, 11}}));
	EXPECT_EQ(GuardExitRequests::exitLineTo({9, 9}, {{10, 11}, {11, 11}}), (std::vector<Cell>{{10, 11}, {11, 11}}));
}

TEST(GuardExitRequestsTest, LeavesTheNewestGuardBesideTheLongHouseLineAlone)
{
	const auto line = cellsFrom({20, 290}, 1, 0, 8);
	EXPECT_EQ(GuardExitRequests::choose({steppingAside(1, {200.1095f, 2898.835f}), leaving(2, {194.2f, 2900.98f})}, line), Asked({1}));
}

TEST(GuardExitRequestsTest, LeavesTheNewestGuardBesideTheSiegeGroundsLineAlone)
{
	const auto line = cellsFrom({157, 195}, 0, 1, 8);
	EXPECT_EQ(GuardExitRequests::choose({steppingAside(1, {1571.9982f, 1948.7101f}), leaving(2, {1575.1748f, 1943.1952f})}, line), Asked({1}));
}

TEST(GuardExitRequestsTest, AsksBothGuardsOnTheOutpostLineNewestFirst)
{
	const auto line = cellsFrom({37, 308}, 0, -1, 8);
	EXPECT_EQ(GuardExitRequests::choose({steppingAside(1, {374.1285f, 3081.5007f}), leaving(2, {375.2727f, 3087.0093f})}, line), Asked({2, 1}));
}

TEST(GuardExitRequestsTest, AsksTheGuardBeforeTheTavern)
{
	const auto line = cellsFrom({162, 329}, 1, 0, 8);
	EXPECT_EQ(GuardExitRequests::choose({leaving(2, {1618.0615f, 3299.8699f})}, line), Asked({2}));
}

TEST(GuardExitRequestsTest, AsksThePreviousGuardWhenTheLineIsFree)
{
	const auto line = cellsFrom({20, 290}, 1, 0, 8);
	EXPECT_EQ(GuardExitRequests::choose({leaving(1, {194.1999f, 2900.98f})}, line), Asked({1}));
}

TEST(GuardExitRequestsTest, AsksNobodyFurtherBackWhenThePreviousGuardIsAlreadyGone)
{
	const auto line = cellsFrom({20, 290}, 1, 0, 8);
	const Point away{500.0f, 500.0f};
	EXPECT_TRUE(GuardExitRequests::choose({leaving(1, away), steppingAside(2, away)}, line).empty());
	EXPECT_TRUE(GuardExitRequests::choose({leaving(1, away), {2, away, true, false, false}}, line).empty());
	EXPECT_TRUE(GuardExitRequests::choose({}, line).empty());
}

TEST(GuardExitRequestsTest, DoesNotFallBackBehindABusyGuardOnTheLine)
{
	const auto line = cellsFrom({20, 290}, 1, 0, 8);
	const Sibling busy{1, {205.0f, 2900.0f}, false, true, false};
	EXPECT_TRUE(GuardExitRequests::choose({busy, leaving(2, {194.2f, 2900.98f})}, line).empty());
}

TEST(GuardExitRequestsTest, AsksTheTwoNewestOfThreeAtTheBarrow)
{
	const auto line = cellsFrom({218, 310}, 1, 0, 8);
	const Point third{2186.48f, 3102.4675f};
	EXPECT_EQ(GuardExitRequests::choose({steppingAside(2, third), steppingAside(3, third), leaving(4, {2179.0f, 3100.0129f})}, line), Asked({4, 3}));
}
