#include <gtest/gtest.h>

#include "GameLogic/TargetScanSlot.h"

namespace
{
const TargetScanKey Key{7, 4, 4, 2};

struct Scene
{
	VersionGrid grid;
	TargetScanSlot slot;

	Scene()
	{
		grid.reset(16, 16);
		slot.fill(Key, CellBox{2, 2, 6, 6}, grid.serial());
	}
};
}

TEST(TargetScanSlotTest, HitWhenNothingChanged)
{
	Scene scene;
	EXPECT_TRUE(scene.slot.usableFor(Key, scene.grid));
}

TEST(TargetScanSlotTest, EmptySlotIsNeverUsable)
{
	Scene scene;
	TargetScanSlot empty;
	EXPECT_FALSE(empty.usableFor(Key, scene.grid));
}

TEST(TargetScanSlotTest, ChangeInBoxInvalidates)
{
	Scene scene;
	scene.grid.bumpCell(6, 6);
	EXPECT_FALSE(scene.slot.usableFor(Key, scene.grid));
}

TEST(TargetScanSlotTest, ChangeOutsideBoxKeeps)
{
	Scene scene;
	scene.grid.bumpCell(7, 7);
	EXPECT_TRUE(scene.slot.usableFor(Key, scene.grid));
}

TEST(TargetScanSlotTest, EveryKeyFieldCounts)
{
	Scene scene;
	const auto misses = [&](auto change)
	{
		TargetScanKey key = Key;
		change(key);
		return !scene.slot.usableFor(key, scene.grid);
	};
	EXPECT_TRUE(misses([](TargetScanKey &key) { key.me = 8; }));
	EXPECT_TRUE(misses([](TargetScanKey &key) { key.cellX = 5; }));
	EXPECT_TRUE(misses([](TargetScanKey &key) { key.cellY = 5; }));
	EXPECT_TRUE(misses([](TargetScanKey &key) { key.reach = 3; }));
}
