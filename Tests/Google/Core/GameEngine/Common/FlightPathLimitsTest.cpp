#include <gtest/gtest.h>

#include "GameLogic/Module/FlightPathLimits.h"

TEST(FlightPathLimitsTest, KeepsValidCount)
{
	EXPECT_EQ(FlightPathLimits::loadedPointCount(11, 11), 11);
}

TEST(FlightPathLimitsTest, DropsCorruptCount)
{
	EXPECT_EQ(FlightPathLimits::loadedPointCount(200, 11), 0);
}
