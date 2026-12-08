#include <gtest/gtest.h>

#include <cstring>
#include <numeric>

#include "GameLogic/RetailLogicBenchmarkStats.h"

using RetailLogicBenchmark::Counter;
using RetailLogicBenchmark::counterName;
using RetailLogicBenchmark::summarize;

TEST(RetailLogicBenchmarkStats, MedianOfOddAndEven)
{
	EXPECT_DOUBLE_EQ(summarize({5, 1, 3}).median, 3.0);
	EXPECT_DOUBLE_EQ(summarize({4, 1, 3, 2}).median, 2.5);
}

TEST(RetailLogicBenchmarkStats, P99AndMaxOfHundred)
{
	std::vector<std::uint64_t> v(100);
	std::iota(v.begin(), v.end(), 1);
	EXPECT_DOUBLE_EQ(summarize(v).p99, 99.0);
	EXPECT_DOUBLE_EQ(summarize(v).max, 100.0);
	EXPECT_DOUBLE_EQ(summarize(v).mean, 50.5);
}

TEST(RetailLogicBenchmarkStats, P99OfSingleAndSmall)
{
	EXPECT_DOUBLE_EQ(summarize({7}).p99, 7.0);
	EXPECT_DOUBLE_EQ(summarize({1, 2, 3}).p99, 3.0);
}

TEST(RetailLogicBenchmarkStats, EmptyIsZero)
{
	EXPECT_DOUBLE_EQ(summarize({}).median, 0.0);
	EXPECT_DOUBLE_EQ(summarize({}).p99, 0.0);
	EXPECT_DOUBLE_EQ(summarize({}).max, 0.0);
	EXPECT_DOUBLE_EQ(summarize({}).mean, 0.0);
}

TEST(RetailLogicBenchmarkStats, EveryCounterHasAName)
{
	for (std::size_t i = 0; i < RetailLogicBenchmark::kCounterCount; ++i)
		EXPECT_STRNE(counterName(static_cast<Counter>(i)), "unknown");
	EXPECT_STREQ(counterName(Counter::Count), "unknown");
}
