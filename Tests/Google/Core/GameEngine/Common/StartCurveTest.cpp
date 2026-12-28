#include <gtest/gtest.h>

#include <cmath>

#include "GameLogic/StartCurve.h"

namespace
{
struct Math
{
	static float sqrt(float value) { return std::sqrt(value); }
	static float atan2(float y, float x) { return std::atan2(y, x); }
	static float sin(float value) { return std::sin(value); }
	static float cos(float value) { return std::cos(value); }
	static float ceil(float value) { return std::ceil(value); }
};

struct Point
{
	float x;
	float y;
};

Point curveEnd(Point start, float radius, Point corner)
{
	const float direction = 1.0f;
	const float centreX = start.x;
	const float centreY = start.y + direction * radius;
	const float angle = StartCurve::sweep<Math>(radius, direction, 1.0f, 0.0f, corner.x - centreX, corner.y - centreY, true);
	return {centreX + radius * std::sin(angle), centreY - radius * std::cos(angle)};
}
}

TEST(StartCurveTest, HordePathHasAPointHalfwayFromTheCurveEndToTheKeptCorner)
{
	EXPECT_NEAR(StartCurve::halfway(171.1061f, 525.0f), 348.053f, 0.001f);
	EXPECT_NEAR(StartCurve::halfway(2907.6321f, 3245.0f), 3076.3159f, 0.001f);
}

TEST(StartCurveTest, CatapultPathHasAPointHalfwayFromTheCurveEndToTheKeptCorner)
{
	EXPECT_NEAR(StartCurve::halfway(2016.5038f, 2785.0f), 2400.752f, 0.001f);
	EXPECT_NEAR(StartCurve::halfway(2007.9366f, 2455.0f), 2231.4683f, 0.001f);
}

TEST(StartCurveTest, HordeEndsOnTheHeadingFromTheCircleCentreToTheKeptCorner)
{
	const Point end = curveEnd({150.0f, 2900.0f}, 33.0f, {525.0f, 3245.0f});
	EXPECT_NEAR(end.x, 171.11f, 0.02f);
	EXPECT_NEAR(end.y, 2907.63f, 0.02f);
}

TEST(StartCurveTest, CatapultEndsOnTheHeadingFromTheCircleCentreToTheKeptCorner)
{
	const Point end = curveEnd({2005.0f, 2005.0f}, 24.0f, {2785.0f, 2455.0f});
	EXPECT_NEAR(end.x, 2016.50f, 0.02f);
	EXPECT_NEAR(end.y, 2007.94f, 0.02f);
}

TEST(StartCurveTest, AGuardWhoseWideCurveABuildingBlocksTriesATightOneWhenHeStepsAsideOnFoot)
{
	using StartCurve::Stop;
	const StartCurve::Departure guard{.stepsAside = true, .onGround = true, .twoLegs = true, .wideStop = Stop::Building};
	EXPECT_TRUE(guard.triesTightCurve());
	const auto with = [&](auto change) {
		auto other = guard;
		change(other);
		return other.triesTightCurve();
	};
	EXPECT_FALSE(with([](auto& other) { other.stepsAside = false; }));
	EXPECT_FALSE(with([](auto& other) { other.onGround = false; }));
	EXPECT_FALSE(with([](auto& other) { other.twoLegs = false; }));
	EXPECT_FALSE(with([](auto& other) { other.wideStop = Stop::None; }));
	EXPECT_FALSE(with([](auto& other) { other.wideStop = Stop::Other; }));
}

TEST(StartCurveTest, TheTightCurveHasARadiusOfFiveOrHalfTheWay)
{
	EXPECT_FLOAT_EQ(StartCurve::tightRadius(30.0f), 5.0f);
	EXPECT_FLOAT_EQ(StartCurve::tightRadius(10.0f), 5.0f);
	EXPECT_FLOAT_EQ(StartCurve::tightRadius(8.0f), 4.0f);
}

TEST(StartCurveTest, TheTightCurveFollowsTheRecordedPointsOfTheTavernGuard)
{
	const auto points = StartCurve::tightCurve<Math>({3200.5f, 520.0f}, {0.0f, 1.0f}, 1.0f, {3170.5f, 520.0f});
	ASSERT_EQ(points.size(), 2u);
	EXPECT_NEAR(points[0].x, 3199.04f, 0.15f);
	EXPECT_NEAR(points[0].y, 523.52f, 0.15f);
	EXPECT_NEAR(points[1].x, 3195.52f, 0.15f);
	EXPECT_NEAR(points[1].y, 525.00f, 0.15f);
}

TEST(StartCurveTest, TheTightCurveTurnsToEitherSide)
{
	const auto points = StartCurve::tightCurve<Math>({0.0f, 0.0f}, {1.0f, 0.0f}, -1.0f, {0.0f, -30.0f});
	ASSERT_FALSE(points.empty());
	EXPECT_GT(points.front().x, 0.0f);
	EXPECT_LT(points.front().y, 0.0f);
}

TEST(StartCurveTest, AShallowTurnGetsNoTightCurveOfASinglePoint)
{
	const float turn = 0.49f;
	EXPECT_TRUE(StartCurve::tightCurve<Math>({0.0f, 0.0f}, {1.0f, 0.0f}, 1.0f,
		{20.5f * std::cos(turn), 20.5f * std::sin(turn)}).empty());
}

TEST(StartCurveTest, ShallowTurnNeverSweepsAroundTheCircle)
{
	const float degree = 3.14159265358979323846f / 180.0f;
	for (const float radius : {24.0f, 33.0f, 48.0f})
		for (int turn = 12; turn <= 90; turn += 3)
			for (int lengths = 2; lengths <= 20; ++lengths)
				for (const float direction : {1.0f, -1.0f})
				{
					const float length = radius * static_cast<float>(lengths);
					const float x = length * std::cos(turn * degree);
					const float y = direction * length * std::sin(turn * degree) - direction * radius;
					const float angle = StartCurve::sweep<Math>(radius, direction, 1.0f, 0.0f, x, y, true) * direction;
					EXPECT_GE(angle, 0.0f) << radius << " " << turn << " " << lengths << " " << direction;
					EXPECT_LE(angle, (turn + 30.5f) * degree) << radius << " " << turn << " " << lengths << " " << direction;
				}
}
