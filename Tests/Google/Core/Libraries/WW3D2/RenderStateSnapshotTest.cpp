#include <gtest/gtest.h>

#include "RenderStateSnapshot.h"

#include <cstring>
#include <cstdint>
#include <set>

namespace
{
using namespace Render;

void Set_Slot(StateSnapshots &snapshots, StateBlock &live, std::size_t slot, std::optional<std::uint32_t> value)
{
	const auto previous = live.Value(slot);
	if (previous == value)
		return;
	snapshots.Changed(slot, previous, value);
	live.Set(slot, value);
}

TEST(RenderStateSnapshot, SlotsCoverEveryRenderAndStageState)
{
	StateBlock block;
	block.Set(Render_State_Slot(255), 7u);
	block.Set(Stage_State_Slot(7, 31), 9u);
	block.Set(Stage_State_Slot(2, 5), 11u);
	EXPECT_EQ(block.Value(Render_State_Slot(255)), 7u);
	EXPECT_EQ(block.Value(Stage_State_Slot(7, 31)), 9u);
	EXPECT_EQ(block.Value(Stage_State_Slot(2, 5)), 11u);
	EXPECT_EQ(Stage_State_Slot(7, 31), SnapshotSlots - 1);
}

TEST(RenderStateSnapshot, IncrementalHashMatchesFullHash)
{
	StateSnapshots snapshots;
	StateBlock live;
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
	a.Set(Render_State_Slot(3), 1u);
	b.Set(Render_State_Slot(4), 1u);
	EXPECT_NE(Block_Hash(a), Block_Hash(b));
	StateBlock c;
	c.Set(Stage_State_Slot(0, 3), 1u);
	EXPECT_NE(Block_Hash(a), Block_Hash(c));
}

TEST(RenderStateSnapshot, CleanDrawsReuseTheLastId)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t first = snapshots.Capture(live);
	EXPECT_EQ(snapshots.Capture(live), first);
	EXPECT_EQ(snapshots.Capture(live), first);
	EXPECT_EQ(snapshots.Frame_Stats().draws, 3u);
	EXPECT_EQ(snapshots.Frame_Stats().dirty, 1u);
	EXPECT_EQ(snapshots.Distinct(), 1u);
}

TEST(RenderStateSnapshot, WritingTheLegacyMarkerCreatesAKnownState)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t unknown = snapshots.Capture(live);
	const std::size_t textureFactor = Render_State_Slot(60);
	Set_Slot(snapshots, live, textureFactor, 0x12345678u);
	const std::uint32_t written = snapshots.Capture(live);
	EXPECT_NE(written, unknown);
	EXPECT_FALSE(snapshots.Block(unknown).Value(textureFactor).has_value());
	EXPECT_EQ(snapshots.Block(written).Value(textureFactor), 0x12345678u);
}

TEST(RenderStateSnapshot, KnownZeroAndUnsetHaveDifferentKeys)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t unset = snapshots.Capture(live);
	const auto unsetHash = snapshots.Hash();
	const std::size_t slot = Render_State_Slot(168);
	Set_Slot(snapshots, live, slot, 0u);
	const std::uint32_t zero = snapshots.Capture(live);
	EXPECT_NE(zero, unset);
	EXPECT_NE(snapshots.Hash(), unsetHash);
	EXPECT_NE(snapshots.Block(zero), snapshots.Block(unset));
	EXPECT_EQ(snapshots.Block(zero).Value(slot), 0u);
}

TEST(RenderStateSnapshot, ReturningToAnEarlierStateReusesItsBlock)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t a = snapshots.Capture(live);
	Set_Slot(snapshots, live, Render_State_Slot(27), 1);
	const std::uint32_t b = snapshots.Capture(live);
	Set_Slot(snapshots, live, Render_State_Slot(27), std::nullopt);
	const std::uint32_t c = snapshots.Capture(live);
	EXPECT_NE(a, b);
	EXPECT_EQ(a, c);
	EXPECT_EQ(snapshots.Distinct(), 2u);
	EXPECT_EQ(snapshots.Frame_Stats().dirty, 3u);
	EXPECT_EQ(snapshots.Block(b).Value(Render_State_Slot(27)), 1u);
}

TEST(RenderStateSnapshot, FogDistancesAndInsertSnapshotSurviveCacheDiscard)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	float end = 1000.0f;
	std::uint32_t endBits;
	std::memcpy(&endBits, &end, sizeof(endBits));
	Set_Slot(snapshots, live, SnapshotFogStart, 0u);
	Set_Slot(snapshots, live, SnapshotFogEnd, endBits);
	Set_Slot(snapshots, live, Render_State_Slot(168), 7u);
	const auto inserted = snapshots.Capture(live);

	snapshots.Discard_Live(live, false);
	EXPECT_EQ(live.Value(SnapshotFogStart), 0u);
	EXPECT_EQ(live.Value(SnapshotFogEnd), endBits);
	EXPECT_FALSE(live.Value(Render_State_Slot(168)));
	EXPECT_EQ(snapshots.Block(inserted).Value(Render_State_Slot(168)), 7u);
	EXPECT_EQ(snapshots.Block(snapshots.Capture(live)).Value(SnapshotFogEnd), endBits);
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));

	snapshots.Discard_Live(live, true);
	EXPECT_FALSE(live.Value(SnapshotFogStart));
	EXPECT_FALSE(live.Value(SnapshotFogEnd));
	EXPECT_EQ(snapshots.Distinct(), 0u);
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));
}

TEST(RenderStateSnapshot, EveryCaptureEqualsTheLiveCachesAfterRandomWrites)
{
	StateSnapshots snapshots;
	StateBlock live;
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
		ASSERT_EQ(snapshots.Block(id), live) << "draw " << draw;
		hashes.insert(Block_Hash(live));
	}
	EXPECT_EQ(snapshots.Distinct(), hashes.size());
}

TEST(RenderStateSnapshot, AMissedChangeLeavesTheSnapshotStale)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t id = snapshots.Capture(live);
	live.Set(Render_State_Slot(7), 1u);
	EXPECT_EQ(snapshots.Capture(live), id);
	EXPECT_NE(snapshots.Block(id), live);
}

TEST(RenderStateSnapshot, AStaleHashStillInternsTheLiveBlock)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	const std::uint32_t a = snapshots.Capture(live);
	live.Set(Render_State_Slot(7), 1u);
	snapshots.Changed(Render_State_Slot(9), 0, 0);
	const std::uint32_t b = snapshots.Capture(live);
	EXPECT_NE(a, b);
	EXPECT_EQ(snapshots.Block(b), live);
}

TEST(RenderStateSnapshot, BeginFrameDropsTheTable)
{
	StateSnapshots snapshots;
	StateBlock live;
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
	EXPECT_EQ(snapshots.Block(id), live);
}

TEST(RenderStateSnapshot, MaxAnisotropySurvivesCacheDiscard)
{
	StateSnapshots snapshots;
	StateBlock live;
	snapshots.Reset(live);
	constexpr std::size_t maxAnisotropyState = 21;
	for (std::size_t stage = 0; stage < SnapshotStages; ++stage)
		Set_Slot(snapshots, live, Stage_State_Slot(stage, maxAnisotropyState), 2u);
	Set_Slot(snapshots, live, Stage_State_Slot(0, 16), 3u);

	snapshots.Discard_Live(live, false);
	for (std::size_t stage = 0; stage < SnapshotStages; ++stage)
		EXPECT_EQ(live.Value(Stage_State_Slot(stage, maxAnisotropyState)), 2u);
	EXPECT_FALSE(live.Value(Stage_State_Slot(0, 16)));
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));

	snapshots.Discard_Live(live, true);
	for (std::size_t stage = 0; stage < SnapshotStages; ++stage)
		EXPECT_FALSE(live.Value(Stage_State_Slot(stage, maxAnisotropyState)));
	EXPECT_EQ(snapshots.Hash(), Block_Hash(live));
}
}
