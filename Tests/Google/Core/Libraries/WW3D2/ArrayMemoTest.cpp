#include <gtest/gtest.h>

#include <optional>

#include "WW3D2/ArrayMemo.h"

TEST(ArrayMemo, ComputesOncePerKeyAndReturnsTheStoredValue)
{
	ArrayMemo<3, std::optional<int>> memo;
	int calls = 0;
	const auto compute = [&calls](int value) {
		return [&calls, value]() -> std::optional<int> {
			++calls;
			return value;
		};
	};
	const auto &first = memo.get({1, 2, 3}, compute(10));
	const auto &again = memo.get({1, 2, 3}, compute(99));
	const auto &other = memo.get({1, 2, 4}, compute(20));
	EXPECT_EQ(calls, 2);
	EXPECT_EQ(&first, &again);
	EXPECT_EQ(*again, 10);
	EXPECT_EQ(*other, 20);
	EXPECT_EQ(memo.hits(), 1u);
	EXPECT_EQ(memo.size(), 2u);
}

TEST(ArrayMemo, KeepsAnEmptyResultSoFailuresAreNotRecomputed)
{
	ArrayMemo<1, std::optional<int>> memo;
	int calls = 0;
	const auto refuse = [&calls]() -> std::optional<int> {
		++calls;
		return std::nullopt;
	};
	EXPECT_FALSE(memo.get({7}, refuse).has_value());
	EXPECT_FALSE(memo.get({7}, refuse).has_value());
	EXPECT_EQ(calls, 1);
}
