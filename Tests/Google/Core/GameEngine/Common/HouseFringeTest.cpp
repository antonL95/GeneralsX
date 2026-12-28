#include <gtest/gtest.h>

#include <cmath>
#include <string>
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
			case 'H': return Cover::OwnHouse;
			case 'B': return Cover::OtherObstacle;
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
		const Cover cover = ground(x, y);
		if (cover != Cover::Clear && cover != Cover::OwnHouse)
			return false;
		if (cover == Cover::Clear && HouseFringe::isNarrow(x, y, true, ground) &&
			!HouseFringe::isNarrowOnlyByHouse(x, y, ground))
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
}

TEST(HouseFringeTest, ATightCurveBesideTheHouseWithAnOpenWayBackIsTaken)
{
	EXPECT_TRUE(tightCurveSurvives(OPEN_WAY, {85.0f, 45.0f}, {0.0f, 1.0f}, {15.0f, 45.0f}));
}

TEST(HouseFringeTest, ATerrainPinchOnTheWayBackKeepsTheOriginalWay)
{
	EXPECT_FALSE(tightCurveSurvives(PINCHED_WAY, {85.0f, 45.0f}, {0.0f, 1.0f}, {15.0f, 45.0f}));
}

TEST(HouseFringeTest, OpenGroundBesideTheHouseIsNarrowOnlyByTheHouse)
{
	EXPECT_TRUE(HouseFringe::isNarrow(8, 4, true, OPEN_WAY));
	EXPECT_FALSE(HouseFringe::isNarrow(8, 4, false, OPEN_WAY));
	EXPECT_TRUE(HouseFringe::isNarrowOnlyByHouse(8, 4, OPEN_WAY));
	EXPECT_FALSE(HouseFringe::isNarrow(4, 2, true, OPEN_WAY));
	EXPECT_FALSE(HouseFringe::isNarrowOnlyByHouse(4, 2, OPEN_WAY));
}

TEST(HouseFringeTest, AnotherBuildingBesideTheCellStillMakesItNarrow)
{
	const Ground ground{{
		".....",
		"..B..",
		".....",
		".HHH.",
	}};
	EXPECT_TRUE(HouseFringe::isNarrow(2, 2, true, ground));
	EXPECT_FALSE(HouseFringe::isNarrowOnlyByHouse(2, 2, ground));
	EXPECT_TRUE(HouseFringe::isNarrowOnlyByHouse(1, 2, ground));
}

TEST(HouseFringeTest, BanksOnTheFarSideOfTheHouseFringeStillMakeItNarrow)
{
	const Ground ground{{
		"HHH",
		"#.#",
		"###",
	}};
	EXPECT_FALSE(HouseFringe::isNarrowOnlyByHouse(1, 1, ground));
}
