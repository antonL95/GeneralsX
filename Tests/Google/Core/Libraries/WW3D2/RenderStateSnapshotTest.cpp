#include <gtest/gtest.h>

#include "RenderStateSnapshot.h"

#include <cstdint>
#include <set>

namespace
{
using namespace Render;

StateBlock Marked_Block()
{
	StateBlock block;
	for (auto &value : block.render)
		value = SnapshotUnknownValue;
	for (auto &stage : block.stage)
		for (auto &value : stage)
			value = SnapshotUnknownValue;
	return block;
}

void Set_Slot(StateSnapshots &snapshots, StateBlock &live, std::size_t slot, std::uint32_t value)
{
	std::uint32_t &target = slot < SnapshotRenderStates ? live.render[slot]
		: live.stage[(slot - SnapshotRenderStates) / SnapshotStageStates][(slot - SnapshotRenderStates) % SnapshotStageStates];
	if (target == value)
		return;
	snapshots.Changed(slot, target, value);
	target = value;
}

TEST(RenderStateSnapshot, SlotsCoverEveryRenderAndStageState)
{
	StateBlock block;
	block.render[255] = 7;
	block.stage[7][31] = 9;
	block.stage[2][5] = 11;
	EXPECT_EQ(Slot_Value(block, Render_State_Slot(255)), 7u);
	EXPECT_EQ(Slot_Value(block, Stage_State_Slot(7, 31)), 9u);
	EXPECT_EQ(Slot_Value(block, Stage_State_Slot(2, 5)), 11u);
	EXPECT_EQ(Stage_State_Slot(7, 31), SnapshotSlots - 1);
	EXPECT_EQ(sizeof(StateBlock), SnapshotSlots * sizeof(std::uint32_t));
}

TEST(RenderStateSnapshot, IncrementalHashMatchesFullHash)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));
	std::uint32_t seed = 12345;
	for (int i = 0; i < 5000; ++i)
	{
		seed = seed * 1664525u + 1013904223u;
		const std::size_t slot = seed % SnapshotSlots;
		seed = seed * 1664525u + 1013904223u;
		Set_Slot(snapshots, live, slot, seed % 7);
	}
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));
}

TEST(RenderStateSnapshot, HashSeesSlotAndValue)
{
	StateBlock a;
	StateBlock b;
	a.render[3] = 1;
	b.render[4] = 1;
	EXPECT_NE(Block_Hash(a), Block_Hash(b));
	StateBlock c;
	c.stage[0][3] = 1;
	EXPECT_NE(Block_Hash(a), Block_Hash(c));
}

TEST(RenderStateSnapshot, CleanDrawsReuseTheLastId)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	const std::uint32_t first = snapshots.Capture(live);
	EXPECT_EQ(snapshots.Capture(live), first);
	EXPECT_EQ(snapshots.Capture(live), first);
	EXPECT_EQ(snapshots.Frame_Stats().draws, 3u);
	EXPECT_EQ(snapshots.Frame_Stats().dirty, 1u);
	EXPECT_EQ(snapshots.Distinct(), 1u);
}

TEST(RenderStateSnapshot, ReturningToAnEarlierStateReusesItsBlock)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	const std::uint32_t a = snapshots.Capture(live);
	Set_Slot(snapshots, live, Render_State_Slot(27), 1);
	const std::uint32_t b = snapshots.Capture(live);
	Set_Slot(snapshots, live, Render_State_Slot(27), SnapshotUnknownValue);
	const std::uint32_t c = snapshots.Capture(live);
	EXPECT_NE(a, b);
	EXPECT_EQ(a, c);
	EXPECT_EQ(snapshots.Distinct(), 2u);
	EXPECT_EQ(snapshots.Frame_Stats().dirty, 3u);
	EXPECT_TRUE(Same_Block(snapshots.Block(b), [&] { StateBlock s = live; s.render[27] = 1; return s; }()));
}

TEST(RenderStateSnapshot, EveryCaptureEqualsTheLiveCachesAfterRandomWrites)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	std::uint32_t seed = 99;
	std::set<std::uint64_t> hashes;
	for (int draw = 0; draw < 3000; ++draw)
	{
		seed = seed * 1664525u + 1013904223u;
		const int writes = static_cast<int>(seed % 4);
		for (int w = 0; w < writes; ++w)
		{
			seed = seed * 1664525u + 1013904223u;
			const std::size_t slot = (seed >> 8) % 24 + (seed & 1 ? 0 : SnapshotRenderStates);
			seed = seed * 1664525u + 1013904223u;
			Set_Slot(snapshots, live, slot, seed % 3);
		}
		const std::uint32_t id = snapshots.Capture(live);
		ASSERT_TRUE(Same_Block(snapshots.Block(id), live)) << "draw " << draw;
		hashes.insert(Block_Hash(live));
	}
	EXPECT_EQ(snapshots.Distinct(), hashes.size());
}

TEST(RenderStateSnapshot, AMissedChangeLeavesTheSnapshotStale)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	const std::uint32_t id = snapshots.Capture(live);
	live.render[7] = 1;
	EXPECT_EQ(snapshots.Capture(live), id);
	EXPECT_FALSE(Same_Block(snapshots.Block(id), live));
}

TEST(RenderStateSnapshot, AStaleHashStillInternsTheLiveBlock)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	const std::uint32_t a = snapshots.Capture(live);
	live.render[7] = 1;
	snapshots.Changed(Render_State_Slot(9), 0, 0);
	const std::uint32_t b = snapshots.Capture(live);
	EXPECT_NE(a, b);
	EXPECT_TRUE(Same_Block(snapshots.Block(b), live));
}

TEST(RenderStateSnapshot, BeginFrameDropsTheTable)
{
	StateSnapshots snapshots;
	StateBlock live = Marked_Block();
	snapshots.Reset(live);
	snapshots.Capture(live);
	Set_Slot(snapshots, live, Render_State_Slot(1), 5);
	snapshots.Capture(live);
	EXPECT_EQ(snapshots.Distinct(), 2u);
	snapshots.Begin_Frame();
	EXPECT_EQ(snapshots.Distinct(), 0u);
	EXPECT_EQ(snapshots.Frame_Stats().draws, 0u);
	const std::uint32_t id = snapshots.Capture(live);
	EXPECT_EQ(id, 0u);
	EXPECT_EQ(snapshots.Frame_Stats().dirty, 1u);
	EXPECT_TRUE(Same_Block(snapshots.Block(id), live));
}
}
