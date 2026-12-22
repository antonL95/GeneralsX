#include <cmath>
#include <gtest/gtest.h>

#include "GameLogic/CellReach.h"

using CellReach::Footprint;

namespace
{
float testCeil(float v) { return std::ceil(v); }
}

TEST(CellReachTest, StandingCellReachUsesCeiling)
{
	EXPECT_EQ(CellReach::standingCellReach(0.0f, 10.0f, &testCeil), 0);
	EXPECT_EQ(CellReach::standingCellReach(9.0f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::standingCellReach(10.0f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::standingCellReach(11.5f, 10.0f, &testCeil), 2);
	EXPECT_EQ(CellReach::standingCellReach(20.0f, 10.0f, &testCeil), 2);
	EXPECT_EQ(CellReach::standingCellReach(25.0f, 10.0f, &testCeil), 3);
	EXPECT_EQ(CellReach::standingCellReach(35.0f, 10.0f, &testCeil), 4);
	EXPECT_EQ(CellReach::standingCellReach(36.0f, 10.0f, &testCeil), 4);
}

TEST(CellReachTest, StructureCellBoundsMatchSymmetricTowerReach)
{
	const int reach = CellReach::standingCellReach(11.5f, 10.0f, &testCeil);
	EXPECT_TRUE((Footprint{17, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_FALSE((Footprint{16, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_TRUE((Footprint{28, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
	EXPECT_FALSE((Footprint{29, 110, 1, false}).withinCellBounds(20, 24, 108, 112, reach));
}

TEST(CellReachTest, ThreeCellAttackerAgainstTwoCellTarget)
{
	const Footprint original{150, 310, 1, false};
	const Footprint shifted{151, 310, 1, false};
	const Footprint before{154, 310, 1, true};
	const Footprint after{155, 310, 1, true};
	EXPECT_TRUE(before.within(original, 2));
	EXPECT_FALSE(after.within(original, 2));
	EXPECT_TRUE(after.within(shifted, 2));
	EXPECT_FALSE(before.within(original, 1));
	EXPECT_TRUE(original.within(before, 2));
	EXPECT_FALSE(original.within(after, 2));
}

TEST(CellReachTest, RearOpeningAndContactNodeUseDifferentReach)
{
	const Footprint victim{210, 190, 1, false};
	const Footprint direct{213, 190, 1, true};
	const Footprint continuing{214, 190, 1, true};
	const Footprint contact{212, 190, 1, true};
	EXPECT_TRUE(direct.within(victim, 1));
	EXPECT_FALSE(continuing.within(victim, 1));
	EXPECT_TRUE(continuing.within({211, 190, 1, false}, 1));
	EXPECT_FALSE(direct.within(victim, 0));
	EXPECT_TRUE(contact.within(victim, 0));
}

TEST(CellReachTest, BothAxesMustClearOnEitherSide)
{
	const Footprint target{150, 310, 1, false};
	EXPECT_TRUE(target.within({154, 314, 1, true}, 2));
	EXPECT_FALSE(target.within({154, 315, 1, true}, 2));
	EXPECT_TRUE(target.within({145, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({144, 305, 1, true}, 2));
	EXPECT_FALSE(target.within({145, 304, 1, true}, 2));
}

TEST(CellReachTest, StrictInteriorSeparatesTwoStructureEdges)
{
	const auto barracks = CellReach::interiorCells(231.27f, 38.7f, 10.0f, std::floor, testCeil);
	const auto tower = CellReach::interiorCells(225.0f, 30.0f, 10.0f, std::floor, testCeil);
	EXPECT_EQ(barracks.first, 19);
	EXPECT_EQ(tower.first, 20);
	EXPECT_EQ(tower.last, 24);
	auto reaches = [](Footprint unit, CellReach::CellSpan span, float range)
	{
		return unit.withinCellBounds(span.first, span.last, 107, 113, CellReach::standingCellReach(range, 10.0f, testCeil));
	};
	for (auto span : {barracks, tower})
	{
		EXPECT_EQ(reaches({15, 110, 1, false}, span, 25), span.first == 19);
		EXPECT_EQ(reaches({15, 110, 1, true}, span, 11.5f), span.first == 19);
		EXPECT_FALSE(reaches({15, 110, 1, false}, span, 20));
		EXPECT_FALSE(reaches({15, 110, 2, false}, span, 10));
		EXPECT_EQ(reaches({15, 110, 2, false}, span, 11.5f), span.first == 19);
		EXPECT_EQ(reaches({15, 110, 3, true}, span, 0), span.first == 19);
	}
	EXPECT_TRUE(reaches({18, 110, 1, false}, tower, 11.5f));
}

TEST(CellReachTest, HordeMembersReachOneCellLessOverCoveredCells)
{
	EXPECT_EQ(CellReach::meleeCellReach(9.0f, 10.0f, &testCeil), 0);
	EXPECT_EQ(CellReach::meleeCellReach(11.5f, 10.0f, &testCeil), 1);
	EXPECT_EQ(CellReach::meleeCellReach(25.0f, 10.0f, &testCeil), 2);
	const auto barracks = CellReach::coveredCells(231.27f, 38.7f, 10.0f, std::floor);
	EXPECT_EQ(barracks.first, 19);
	EXPECT_EQ(barracks.last, 26);
	const auto tower = CellReach::coveredCells(225.0f, 30.0f, 10.0f, std::floor);
	EXPECT_EQ(tower.first, 19);
	EXPECT_EQ(tower.last, 25);
}

TEST(CellReachTest, WalkingSinglesGetNoStructureCellReach)
{
	EXPECT_TRUE(CellReach::structureReachApplies(false, 0.0f));
	EXPECT_FALSE(CellReach::structureReachApplies(false, 0.01f));
	EXPECT_TRUE(CellReach::structureReachApplies(true, 4.0f));
}
