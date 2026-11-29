#include <gtest/gtest.h>

#include "Common/RetailPositionalGain.h"

namespace
{

TEST(RetailPositionalGain, FloorKeepsMinVolumeAudible)
{
	EXPECT_FLOAT_EQ(RetailPositionalGain::combined(0.8f, 0.0f, 0.0f), 0.0f);
	EXPECT_FLOAT_EQ(RetailPositionalGain::combined(0.8f, 0.2f, 0.0f), 0.2f);
	EXPECT_FLOAT_EQ(RetailPositionalGain::combined(0.8f, 0.2f, 0.5f), 0.4f);
	EXPECT_FLOAT_EQ(RetailPositionalGain::combined(0.8f, 1.0f, 0.5f), 1.0f);
}

TEST(RetailPositionalGain, SplitReproducesRetailGainThroughSpatializerClamp)
{
	const float volumes[] = { 0.0f, 0.3f, 0.8f, 1.15f };
	const float floors[] = { 0.0f, 0.2f, 0.8f, 1.0f, 1.4f };
	const float distances[] = { 1.0f, 0.75f, 0.5f, 0.1f, 0.0f };
	for (float volume : volumes)
		for (float floor : floors)
		{
			const RetailPositionalGain::Split split = RetailPositionalGain::split(volume, floor);
			for (float distance : distances)
				EXPECT_NEAR(RetailPositionalGain::clampedSpatialGain(split, distance),
					RetailPositionalGain::combined(volume, floor, distance), 1e-6f)
					<< volume << " " << floor << " " << distance;
		}
}

}
