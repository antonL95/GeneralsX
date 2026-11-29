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

TEST(RetailPositionalGain, RangeKeepsRetailCutoffWhenMinIsNotBelowMax)
{
	const auto linear = [](const RetailPositionalGain::Range& range, float distance) {
		const float clamped = distance < range.minDistance ? range.minDistance : (distance > range.maxDistance ? range.maxDistance : distance);
		return 1.0f - (clamped - range.minDistance) / (range.maxDistance - range.minDistance);
	};
	const RetailPositionalGain::Range ordinary = RetailPositionalGain::linearRange(100.0f, 300.0f);
	EXPECT_FLOAT_EQ(ordinary.minDistance, 100.0f);
	EXPECT_FLOAT_EQ(linear(ordinary, 200.0f), 0.5f);
	for (const float minDistance : { 300.0f, 500.0f })
	{
		const RetailPositionalGain::Range range = RetailPositionalGain::linearRange(minDistance, 300.0f);
		EXPECT_LT(range.minDistance, range.maxDistance);
		EXPECT_FLOAT_EQ(linear(range, 0.0f), 1.0f);
		EXPECT_FLOAT_EQ(linear(range, 299.0f), 1.0f);
		EXPECT_FLOAT_EQ(linear(range, 300.0f), 0.0f);
		EXPECT_FLOAT_EQ(linear(range, 400.0f), 0.0f);
	}
}

}
