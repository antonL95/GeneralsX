#include <gtest/gtest.h>

#include "W3DDevice/GameClient/TerrainTrackLimits.h"

TEST(TerrainTrackLimitsTest, DefaultsUnchanged)
{
	EXPECT_EQ(TerrainTrackLimits::clampedModules(0, 100), 0);
	EXPECT_EQ(TerrainTrackLimits::clampedModules(300, 100), 300);
}

TEST(TerrainTrackLimitsTest, ClampsToFit)
{
	EXPECT_EQ(TerrainTrackLimits::clampedModules(400, 100), 327);
}

TEST(TerrainTrackLimitsTest, ZeroEdges)
{
	EXPECT_EQ(TerrainTrackLimits::clampedModules(10, 0), 0);
}
