#include <gtest/gtest.h>

#include "reflectionarea.h"

TEST(ReflectionAreaTest, EmptyAreaHasNoWater)
{
	ReflectionArea area;
	EXPECT_FALSE(area.any);
}

TEST(ReflectionAreaTest, PolygonFullyOnScreenGivesItsBoundsPlusMargin)
{
	ReflectionArea area;
	EXPECT_TRUE(area.addProjected(-0.5f, -0.25f, 0.5f, 0.25f, 0.05f));
	EXPECT_FLOAT_EQ(area.minX, -0.55f);
	EXPECT_FLOAT_EQ(area.maxY, 0.30f);
}

TEST(ReflectionAreaTest, PolygonPartlyOffScreenIsClippedToTheScreen)
{
	ReflectionArea area;
	EXPECT_TRUE(area.addProjected(-3.0f, -0.5f, 0.0f, 0.5f, 0.05f));
	EXPECT_FLOAT_EQ(area.minX, -1.0f);
	EXPECT_FLOAT_EQ(area.maxX, 0.05f);
}

TEST(ReflectionAreaTest, PolygonFullyOffScreenAddsNothing)
{
	ReflectionArea area;
	EXPECT_FALSE(area.addProjected(1.5f, -0.5f, 3.0f, 0.5f, 0.05f));
	EXPECT_FALSE(area.any);
}

TEST(ReflectionAreaTest, OffScreenPolygonDoesNotStretchTheVisibleOne)
{
	ReflectionArea area;
	area.addProjected(-0.2f, -0.2f, 0.2f, 0.2f, 0.0f);
	area.addProjected(-9.0f, -0.2f, -4.0f, 0.2f, 0.0f);
	EXPECT_FLOAT_EQ(area.minX, -0.2f);
}

TEST(ReflectionAreaTest, TwoVisiblePolygonsGiveTheirUnion)
{
	ReflectionArea area;
	area.addProjected(-0.9f, -0.9f, -0.5f, -0.5f, 0.0f);
	area.addProjected(0.5f, 0.5f, 0.9f, 0.9f, 0.0f);
	EXPECT_FLOAT_EQ(area.minX, -0.9f);
	EXPECT_FLOAT_EQ(area.maxY, 0.9f);
}

TEST(ReflectionAreaTest, FullScreenCoversEverything)
{
	ReflectionArea area;
	area.addFullScreen();
	area.addProjected(-0.1f, -0.1f, 0.1f, 0.1f, 0.0f);
	EXPECT_FLOAT_EQ(area.minX, -1.0f);
	EXPECT_FLOAT_EQ(area.maxX, 1.0f);
}
