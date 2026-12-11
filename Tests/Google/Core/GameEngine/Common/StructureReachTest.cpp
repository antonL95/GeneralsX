#include <cmath>
#include <gtest/gtest.h>

#include "GameLogic/StructureReach.h"

namespace
{
constexpr float TOLERANCE = 1e-4f;
constexpr float RANGE = 11.5f;
constexpr float UNDERSIZE = 2.5f;
constexpr float ATTACKER_RADIUS = 8.0f;
constexpr float ANGLE = 0.5235988f;

float root(float value)
{
	return std::sqrt(value);
}

StructureReach::Part rotatedBox()
{
	StructureReach::Part part;
	part.box = true;
	part.majorRadius = 30.0f;
	part.minorRadius = 20.0f;
	part.centerX = 40.0f;
	part.centerY = 60.0f;
	part.cosAngle = std::cos(ANGLE);
	part.sinAngle = std::sin(ANGLE);
	return part;
}

StructureReach::Nearest fromLocal(const StructureReach::Part& part, float localX, float localY)
{
	const float x = part.centerX + localX * part.cosAngle - localY * part.sinAngle;
	const float y = part.centerY + localX * part.sinAngle + localY * part.cosAngle;
	return StructureReach::nearestPoint(part, x, y, root);
}

bool inReach(const StructureReach::Nearest& nearest, float range)
{
	return StructureReach::edgeDistance(nearest.distance, ATTACKER_RADIUS) <= range;
}
}

TEST(StructureReach, MeasuresToTheFaceOfARotatedBox)
{
	const StructureReach::Part part = rotatedBox();
	const StructureReach::Nearest nearest = fromLocal(part, 49.0f, 0.0f);
	EXPECT_NEAR(nearest.distance, 19.0f, TOLERANCE);
	EXPECT_NEAR(nearest.x, part.centerX + 30.0f * part.cosAngle, TOLERANCE);
	EXPECT_NEAR(nearest.y, part.centerY + 30.0f * part.sinAngle, TOLERANCE);
}

TEST(StructureReach, UnitAt49FromARotatedFaceAt30IsOutOfTheUndersizedReach)
{
	const StructureReach::Part part = rotatedBox();
	EXPECT_NEAR(StructureReach::edgeDistance(fromLocal(part, 49.0f, 0.0f).distance, ATTACKER_RADIUS), 11.0f, TOLERANCE);
	EXPECT_FALSE(inReach(fromLocal(part, 49.0f, 0.0f), RANGE - UNDERSIZE));
	EXPECT_TRUE(inReach(fromLocal(part, 49.0f, 0.0f), RANGE));
	EXPECT_FALSE(inReach(fromLocal(part, 51.0f, 0.0f), RANGE));
}

TEST(StructureReach, UndersizedReachEndsAt47FromTheCentre)
{
	const StructureReach::Part part = rotatedBox();
	EXPECT_TRUE(inReach(fromLocal(part, 46.5f, 0.0f), RANGE - UNDERSIZE));
	EXPECT_FALSE(inReach(fromLocal(part, 47.5f, 0.0f), RANGE - UNDERSIZE));
	EXPECT_TRUE(inReach(fromLocal(part, 46.5f, 19.0f), RANGE - UNDERSIZE));
}

TEST(StructureReach, MeasuresToTheCornerOfARotatedBox)
{
	const StructureReach::Part part = rotatedBox();
	EXPECT_NEAR(fromLocal(part, 35.0f, 26.0f).distance, std::sqrt(61.0f), TOLERANCE);
	EXPECT_NEAR(fromLocal(part, -35.0f, -26.0f).distance, std::sqrt(61.0f), TOLERANCE);
}

TEST(StructureReach, PointInsideABoxHasNoDistance)
{
	const StructureReach::Part part = rotatedBox();
	const float x = part.centerX + 10.0f * part.cosAngle - 5.0f * part.sinAngle;
	const float y = part.centerY + 10.0f * part.sinAngle + 5.0f * part.cosAngle;
	const StructureReach::Nearest nearest = StructureReach::nearestPoint(part, x, y, root);
	EXPECT_FLOAT_EQ(nearest.distance, 0.0f);
	EXPECT_NEAR(nearest.x, x, TOLERANCE);
	EXPECT_NEAR(nearest.y, y, TOLERANCE);
}

TEST(StructureReach, MeasuresToTheRimOfACircle)
{
	StructureReach::Part part;
	part.majorRadius = 30.0f;
	part.centerX = 100.0f;
	part.centerY = 200.0f;
	const StructureReach::Nearest outside = StructureReach::nearestPoint(part, 149.0f, 200.0f, root);
	EXPECT_NEAR(outside.distance, 19.0f, TOLERANCE);
	EXPECT_NEAR(outside.x, 130.0f, TOLERANCE);
	EXPECT_NEAR(outside.y, 200.0f, TOLERANCE);
	EXPECT_TRUE(inReach(StructureReach::nearestPoint(part, 147.0f, 200.0f, root), RANGE - UNDERSIZE));
	EXPECT_FALSE(inReach(StructureReach::nearestPoint(part, 148.0f, 200.0f, root), RANGE - UNDERSIZE));
	const StructureReach::Nearest inside = StructureReach::nearestPoint(part, 110.0f, 210.0f, root);
	EXPECT_FLOAT_EQ(inside.distance, 0.0f);
}

TEST(StructureReach, EdgeDistanceNeverGoesBelowZero)
{
	EXPECT_FLOAT_EQ(StructureReach::edgeDistance(5.0f, ATTACKER_RADIUS), 0.0f);
	EXPECT_FLOAT_EQ(StructureReach::edgeDistance(20.0f, ATTACKER_RADIUS), 12.0f);
}

TEST(StructureReach, ContactReachEndsAtTheLongFaceOfAThinBox)
{
	StructureReach::Part wall;
	wall.box = true;
	wall.majorRadius = 60.0f;
	wall.minorRadius = 5.0f;
	wall.centerX = 10.0f;
	wall.centerY = 20.0f;
	wall.cosAngle = std::cos(ANGLE);
	wall.sinAngle = std::sin(ANGLE);
	const float boundingCircle = std::sqrt(60.0f * 60.0f + 5.0f * 5.0f);
	const StructureReach::Nearest offFace = fromLocal(wall, 0.0f, 25.0f);
	EXPECT_NEAR(offFace.distance, 20.0f, TOLERANCE);
	EXPECT_FALSE(inReach(offFace, RANGE - UNDERSIZE));
	EXPECT_TRUE(StructureReach::edgeDistance(25.0f - boundingCircle, ATTACKER_RADIUS) <= RANGE - UNDERSIZE);
	EXPECT_TRUE(inReach(fromLocal(wall, 0.0f, 21.5f), RANGE - UNDERSIZE));
	EXPECT_FALSE(inReach(fromLocal(wall, 0.0f, 22.5f), RANGE - UNDERSIZE));
	EXPECT_TRUE(inReach(fromLocal(wall, 55.0f, -21.5f), RANGE - UNDERSIZE));
}
