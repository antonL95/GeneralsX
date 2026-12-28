#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "GameLogic/HouseFringe.h"
#include "GameLogic/StartCurve.h"

namespace
{
using HouseFringe::Cover;

struct Math
{
	static float sqrt(float value) { return std::sqrt(value); }
	static float atan2(float y, float x) { return std::atan2(y, x); }
	static float sin(float value) { return std::sin(value); }
	static float cos(float value) { return std::cos(value); }
	static float ceil(float value) { return std::ceil(value); }
};

struct Ground
{
	std::vector<std::string> rows;

	Cover operator()(int x, int y) const
	{
		if (y < 0 || y >= static_cast<int>(rows.size()) || x < 0 || x >= static_cast<int>(rows[y].size()))
			return Cover::Closed;
		switch (rows[y][x])
		{
			case 'H':
			case 'B': return Cover::Building;
			case 'R': return Cover::OtherObstacle;
			case 'C': return Cover::Cliff;
			case '#': return Cover::Closed;
			default: return Cover::Clear;
		}
	}
};

bool mayCross(const Ground& ground, StartCurve::Spot from, StartCurve::Spot to)
{
	constexpr int SAMPLES = 200;
	for (int i = 0; i <= SAMPLES; ++i)
	{
		const float part = static_cast<float>(i) / SAMPLES;
		const int x = static_cast<int>(std::floor((from.x + (to.x - from.x) * part) / 10.0f));
		const int y = static_cast<int>(std::floor((from.y + (to.y - from.y) * part) / 10.0f));
		if (ground.rows[y][x] == 'H')
			continue;
		if (ground(x, y) != Cover::Clear || HouseFringe::blocks(x, y, ground))
			return false;
	}
	return true;
}

bool tightCurveSurvives(const Ground& ground, StartCurve::Spot start, StartCurve::Spot heading, StartCurve::Spot corner)
{
	const auto points = StartCurve::tightCurve<Math>(start, heading, 1.0f, corner);
	if (points.empty())
		return false;
	StartCurve::Spot previous = start;
	for (const StartCurve::Spot& point : points)
	{
		if (!mayCross(ground, previous, point))
			return false;
		previous = point;
	}
	return mayCross(ground, previous, corner);
}

const Ground OPEN_WAY{{
	"............",
	"............",
	"............",
	"............",
	"............",
	"........HHH.",
	"........HHH.",
	"............",
}};

const Ground WAY_PAST_A_TOWER{{
	"............",
	"............",
	"............",
	"...BBB......",
	"............",
	"........HHH.",
	"........HHH.",
	"............",
}};

const Ground WAY_BETWEEN_BUILDINGS{{
	"............",
	"............",
	"............",
	"..BBBB......",
	"............",
	"..BBBB..HHH.",
	"........HHH.",
	"............",
}};

const Ground PINCHED_WAY{{
	"............",
	"............",
	"............",
	"..####......",
	"............",
	"..####..HHH.",
	"........HHH.",
	"............",
}};

const StartCurve::Spot START{85.0f, 45.0f};
const StartCurve::Spot HEADING{0.0f, 1.0f};
const StartCurve::Spot CORNER{15.0f, 45.0f};

struct Placed
{
	int id;
	bool building;
	std::vector<std::pair<int, int>> cells;
};

bool blocksOnceAllStand(const std::vector<Placed>& placed, int x, int y)
{
	std::map<std::pair<int, int>, std::vector<Placed>> owners;
	for (const Placed& entry : placed)
		for (const auto& cell : entry.cells)
			owners[cell].push_back(entry);
	return HouseFringe::blocks(x, y, [&](int cellX, int cellY)
	{
		const auto at = owners.find({cellX, cellY});
		if (at == owners.end())
			return Cover::Clear;
		const auto& standing = at->second;
		return HouseFringe::obstacleCover(std::all_of(standing.begin(), standing.end(),
			[](const Placed& entry) { return entry.building; }));
	});
}
}

TEST(HouseFringeTest, ATightCurveBesideTheHouseWithAnOpenWayBackIsTaken)
{
	EXPECT_TRUE(tightCurveSurvives(OPEN_WAY, START, HEADING, CORNER));
}

TEST(HouseFringeTest, ATightCurvePassesTheCellsBesideAnEnemyTower)
{
	EXPECT_TRUE(tightCurveSurvives(WAY_PAST_A_TOWER, START, HEADING, CORNER));
	EXPECT_TRUE(tightCurveSurvives(WAY_BETWEEN_BUILDINGS, START, HEADING, CORNER));
}

TEST(HouseFringeTest, ATerrainPinchOnTheWayBackKeepsTheOriginalWay)
{
	EXPECT_FALSE(tightCurveSurvives(PINCHED_WAY, START, HEADING, CORNER));
}

TEST(HouseFringeTest, OpenGroundNeverBlocks)
{
	EXPECT_FALSE(HouseFringe::blocks(4, 2, OPEN_WAY));
}

TEST(HouseFringeTest, TheRecordedCellAtTheEdgeOfTheEnemyTowerPasses)
{
	const Ground tower{{
		".....BB",
		"....BBB",
		"....BBB",
		"....BBB",
		".....BB",
	}};
	for (int y = 1; y < 4; ++y)
		EXPECT_FALSE(HouseFringe::blocks(3, y, tower)) << y;
}

TEST(HouseFringeTest, AnotherBuildingBesideTheCellDoesNotCloseIt)
{
	const Ground ground{{
		".....",
		"..B..",
		".....",
		".HHH.",
	}};
	EXPECT_FALSE(HouseFringe::blocks(2, 2, ground));
	EXPECT_FALSE(HouseFringe::blocks(1, 2, ground));
}

TEST(HouseFringeTest, AWaterBankAcrossFromABuildingIsWideEnoughWithoutIt)
{
	const Ground ground{{
		"BBBBB",
		".....",
		"#####",
	}};
	EXPECT_FALSE(HouseFringe::blocks(2, 1, ground));
}

TEST(HouseFringeTest, ACliffAcrossFromABuildingIsNarrowWithoutIt)
{
	const Ground ground{{
		"BBBBB",
		".....",
		"CCCCC",
	}};
	EXPECT_TRUE(HouseFringe::blocks(2, 1, ground));
	const Ground corner{{
		"BBBBB",
		".....",
		"....C",
	}};
	EXPECT_TRUE(HouseFringe::blocks(3, 1, corner));
	EXPECT_FALSE(HouseFringe::blocks(2, 1, corner));
}

TEST(HouseFringeTest, ABankAndABuildingThatAreNarrowOnlyTogetherBlock)
{
	const Ground ground{{
		"B.B",
		"...",
		"###",
	}};
	EXPECT_TRUE(HouseFringe::blocks(1, 1, ground));
	const Ground withoutBank{{
		"B.B",
		"...",
		"...",
	}};
	EXPECT_FALSE(HouseFringe::blocks(1, 1, withoutBank));
}

TEST(HouseFringeTest, BanksOnTheFarSideOfABuildingStillMakeItNarrow)
{
	const Ground ground{{
		"HHH",
		"#.#",
		"###",
	}};
	EXPECT_TRUE(HouseFringe::blocks(1, 1, ground));
}

TEST(HouseFringeTest, ARockATreeOrAWallCountsAsTerrain)
{
	const Ground alone{{
		".....",
		"..R..",
		".....",
	}};
	EXPECT_TRUE(HouseFringe::blocks(2, 2, alone));
	const Ground acrossFromABuilding{{
		"BBBBB",
		".....",
		"..R..",
	}};
	EXPECT_TRUE(HouseFringe::blocks(2, 1, acrossFromABuilding));
}

TEST(HouseFringeTest, OnlyASelectableStructureOfAPeopleIsABuilding)
{
	using HouseFringe::isBuilding;
	for (const char* side : {"Mirkwood", "Rohan", "Harad", "Dale"})
		EXPECT_TRUE(isBuilding({true, true, false, side})) << side;
	for (const char* side : {"Neutral", "Civilian", ""})
		EXPECT_FALSE(isBuilding({true, true, false, side})) << side;
	EXPECT_FALSE(isBuilding({true, false, false, "Mirkwood"}));
	EXPECT_FALSE(isBuilding({true, true, true, "Mirkwood"}));
	EXPECT_FALSE(isBuilding({false, true, false, "Mirkwood"}));
}

TEST(HouseFringeTest, ASelectableMapRockBesideTheWayBackKeepsTheOriginalWay)
{
	const auto besideAn = [](const char* side)
	{
		return HouseFringe::blocks(2, 2, [side](int x, int y)
		{
			return x == 1 && y >= 1 && y <= 3 ? HouseFringe::obstacleCover(HouseFringe::isBuilding({true, true, false, side}))
				: Cover::Clear;
		});
	};
	EXPECT_TRUE(besideAn("Neutral"));
	EXPECT_FALSE(besideAn("Mirkwood"));
}

TEST(HouseFringeTest, TheOrderOfPlacingDoesNotMatter)
{
	std::vector<Placed> placed{
		{7, true, {{0, 0}, {1, 0}, {2, 0}}},
		{9, true, {{2, 0}, {3, 0}, {4, 0}}},
		{12, false, {{4, 0}}},
	};
	const auto byId = [](const Placed& left, const Placed& right) { return left.id < right.id; };
	do
	{
		EXPECT_FALSE(blocksOnceAllStand(placed, 1, 1));
		EXPECT_FALSE(blocksOnceAllStand(placed, 2, 1));
		EXPECT_TRUE(blocksOnceAllStand(placed, 4, 1));
	} while (std::next_permutation(placed.begin(), placed.end(), byId));
}
