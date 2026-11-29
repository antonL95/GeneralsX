#include <gtest/gtest.h>

#include "Common/RetailSuppressionCache.h"

namespace
{

TEST(RetailSuppressionCache, RescansOnlyPastTheRecheckDeltaOrAfterAListChange)
{
	RetailSuppressionCache cache;
	EXPECT_TRUE(cache.stale(0.0f, 0.0f, 10.0f, 0));
	cache.store(100.0f, 200.0f, 0.25f, 1);
	EXPECT_FLOAT_EQ(cache.multiplier, 0.25f);
	EXPECT_FALSE(cache.stale(100.0f, 200.0f, 10.0f, 1));
	EXPECT_FALSE(cache.stale(110.0f, 190.0f, 10.0f, 1));
	EXPECT_TRUE(cache.stale(110.5f, 200.0f, 10.0f, 1));
	EXPECT_TRUE(cache.stale(89.5f, 200.0f, 10.0f, 1));
	EXPECT_TRUE(cache.stale(100.0f, 210.5f, 10.0f, 1));
	EXPECT_TRUE(cache.stale(100.0f, 189.5f, 10.0f, 1));
	EXPECT_TRUE(cache.stale(100.0f, 200.0f, 10.0f, 2));
}

}
