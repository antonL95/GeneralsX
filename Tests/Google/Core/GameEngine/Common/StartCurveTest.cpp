#include <gtest/gtest.h>

#include <cmath>

#include "GameLogic/StartCurve.h"

namespace
{
struct Math
{
	static float sqrt(float value) { return std::sqrt(value); }
	static float atan2(float y, float x) { return std::atan2(y, x); }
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
