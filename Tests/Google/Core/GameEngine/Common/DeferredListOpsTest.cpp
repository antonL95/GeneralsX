#include <gtest/gtest.h>

#include "Common/DeferredListOps.h"

#include <utility>
#include <vector>

TEST(DeferredListOpsTest, AddThenRemoveBeforeFlushLeavesNothing)
{
	DeferredListOps<int> ops;
	std::vector<int> applied;
	std::vector<int> cancelled;
	ops.push(DeferredListOps<int>::Kind::Add, 7);
	ops.push(DeferredListOps<int>::Kind::Remove, 7);
	ops.flush(
		[&](DeferredListOps<int>::Kind, int i, bool) { applied.push_back(i); },
		[&](int i) { cancelled.push_back(i); });
	EXPECT_TRUE(applied.empty());
	EXPECT_EQ(cancelled, std::vector<int>{7});
	EXPECT_TRUE(ops.empty());
}

TEST(DeferredListOpsTest, RemoveThenAddAppliesBothInOrder)
{
	DeferredListOps<int> ops;
	std::vector<std::pair<DeferredListOps<int>::Kind, int>> applied;
	std::vector<int> cancelled;
	ops.push(DeferredListOps<int>::Kind::Remove, 7);
	ops.push(DeferredListOps<int>::Kind::Add, 7);
	ops.flush(
		[&](DeferredListOps<int>::Kind kind, int i, bool) { applied.emplace_back(kind, i); },
		[&](int i) { cancelled.push_back(i); });
	ASSERT_EQ(applied.size(), 2u);
	EXPECT_EQ(applied[0].first, DeferredListOps<int>::Kind::Remove);
	EXPECT_EQ(applied[0].second, 7);
	EXPECT_EQ(applied[1].first, DeferredListOps<int>::Kind::Add);
	EXPECT_EQ(applied[1].second, 7);
	EXPECT_TRUE(cancelled.empty());
}

TEST(DeferredListOpsTest, KeepsPushOrderAcrossItems)
{
	DeferredListOps<int> ops;
	std::vector<std::pair<DeferredListOps<int>::Kind, int>> applied;
	std::vector<int> cancelled;
	ops.push(DeferredListOps<int>::Kind::Add, 1);
	ops.push(DeferredListOps<int>::Kind::Add, 2);
	ops.push(DeferredListOps<int>::Kind::Remove, 1);
	ops.push(DeferredListOps<int>::Kind::Add, 1);
	ops.flush(
		[&](DeferredListOps<int>::Kind kind, int i, bool) { applied.emplace_back(kind, i); },
		[&](int i) { cancelled.push_back(i); });
	ASSERT_EQ(applied.size(), 2u);
	EXPECT_EQ(applied[0].first, DeferredListOps<int>::Kind::Add);
	EXPECT_EQ(applied[0].second, 2);
	EXPECT_EQ(applied[1].first, DeferredListOps<int>::Kind::Add);
	EXPECT_EQ(applied[1].second, 1);
	EXPECT_EQ(cancelled, std::vector<int>{1});
}

TEST(DeferredListOpsTest, AddFloorKeepsForceToBack)
{
	DeferredListOps<int> ops;
	DeferredListOps<int>::Kind seenKind = DeferredListOps<int>::Kind::Add;
	int seenItem = 0;
	bool seenForce = false;
	ops.push(DeferredListOps<int>::Kind::AddFloor, 3, true);
	ops.flush(
		[&](DeferredListOps<int>::Kind kind, int i, bool force) {
			seenKind = kind;
			seenItem = i;
			seenForce = force;
		},
		[&](int) {});
	EXPECT_EQ(seenKind, DeferredListOps<int>::Kind::AddFloor);
	EXPECT_EQ(seenItem, 3);
	EXPECT_TRUE(seenForce);
}

TEST(DeferredListOpsTest, FlushEmptiesTheQueue)
{
	DeferredListOps<int> ops;
	ops.push(DeferredListOps<int>::Kind::Add, 10);
	ops.push(DeferredListOps<int>::Kind::Add, 11);
	EXPECT_EQ(ops.size(), 2u);
	int count = 0;
	ops.flush([&](DeferredListOps<int>::Kind, int, bool) { ++count; }, [&](int) {});
	EXPECT_EQ(count, 2);
	EXPECT_EQ(ops.size(), 0u);
	EXPECT_TRUE(ops.empty());
	int secondCount = 0;
	ops.flush([&](DeferredListOps<int>::Kind, int, bool) { ++secondCount; }, [&](int) { ++secondCount; });
	EXPECT_EQ(secondCount, 0);
}
