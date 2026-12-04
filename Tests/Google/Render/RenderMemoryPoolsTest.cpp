#include "Backend/RenderMemoryPools.h"

#include <gtest/gtest.h>

#include <map>
#include <set>

namespace
{
using namespace Render;

struct FakeMemory
{
	std::uint64_t next = 1;
	std::map<std::uint64_t, std::pair<std::uint32_t, std::uint64_t>> live;

	MemoryBlockSource Source()
	{
		return {[this](std::uint32_t type, std::uint64_t bytes, std::uint64_t &handle) {
					handle = next++;
					live[handle] = {type, bytes};
					return true;
				},
			[this](std::uint64_t handle) { live.erase(handle); }};
	}
};

TEST(RangeAllocator, PlacesAllocationsAtTheirAlignment)
{
	RangeAllocator ranges(1024);
	std::uint64_t a = 0;
	std::uint64_t b = 0;
	std::uint64_t c = 0;
	ASSERT_TRUE(ranges.Allocate(10, 1, a));
	ASSERT_TRUE(ranges.Allocate(100, 256, b));
	ASSERT_TRUE(ranges.Allocate(4, 16, c));
	EXPECT_EQ(a, 0u);
	EXPECT_EQ(b, 256u);
	EXPECT_EQ(c, 16u);
	EXPECT_EQ(ranges.Used(), 114u);
}

TEST(RangeAllocator, RefusesWhatDoesNotFit)
{
	RangeAllocator ranges(512);
	std::uint64_t offset = 0;
	EXPECT_FALSE(ranges.Allocate(513, 1, offset));
	EXPECT_FALSE(ranges.Allocate(0, 1, offset));
	ASSERT_TRUE(ranges.Allocate(300, 1, offset));
	EXPECT_FALSE(ranges.Allocate(100, 256, offset));
	EXPECT_TRUE(ranges.Allocate(100, 16, offset));
	EXPECT_EQ(offset, 304u);
}

TEST(RangeAllocator, MergesFreedNeighboursBackIntoOneRange)
{
	RangeAllocator ranges(4096);
	std::uint64_t offsets[4] = {};
	for (std::uint64_t &offset : offsets)
		ASSERT_TRUE(ranges.Allocate(1024, 1, offset));
	EXPECT_EQ(ranges.Free_Range_Count(), 0u);
	EXPECT_TRUE(ranges.Free(offsets[1]));
	EXPECT_TRUE(ranges.Free(offsets[3]));
	EXPECT_EQ(ranges.Free_Range_Count(), 2u);
	EXPECT_TRUE(ranges.Free(offsets[2]));
	EXPECT_EQ(ranges.Free_Range_Count(), 1u);
	EXPECT_TRUE(ranges.Free(offsets[0]));
	EXPECT_EQ(ranges.Free_Range_Count(), 1u);
	EXPECT_TRUE(ranges.Empty());
	EXPECT_EQ(ranges.Used(), 0u);
	std::uint64_t whole = 1;
	EXPECT_TRUE(ranges.Allocate(4096, 1, whole));
	EXPECT_EQ(whole, 0u);
}

TEST(RangeAllocator, RefusesToFreeWhatItDidNotHandOut)
{
	RangeAllocator ranges(1024);
	std::uint64_t offset = 0;
	ASSERT_TRUE(ranges.Allocate(64, 64, offset));
	EXPECT_FALSE(ranges.Free(offset + 1));
	EXPECT_TRUE(ranges.Free(offset));
	EXPECT_FALSE(ranges.Free(offset));
}

TEST(RangeAllocator, ReusesTheAlignmentPaddingItLeft)
{
	RangeAllocator ranges(1024);
	std::uint64_t small = 0;
	std::uint64_t aligned = 0;
	std::uint64_t filler = 0;
	ASSERT_TRUE(ranges.Allocate(8, 1, small));
	ASSERT_TRUE(ranges.Allocate(64, 512, aligned));
	EXPECT_EQ(aligned, 512u);
	ASSERT_TRUE(ranges.Allocate(256, 8, filler));
	EXPECT_EQ(filler, 8u);
}

TEST(MemoryPools, KeepsLinearAndOptimalResourcesInSeparateBlocks)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const PoolAllocation buffer = pools.Allocate(0, ResourceTiling::Linear, 4096, 256);
	const PoolAllocation image = pools.Allocate(0, ResourceTiling::Optimal, 4096, 256);
	const PoolAllocation secondBuffer = pools.Allocate(0, ResourceTiling::Linear, 4096, 256);
	ASSERT_TRUE(buffer);
	ASSERT_TRUE(image);
	ASSERT_TRUE(secondBuffer);
	EXPECT_NE(buffer.block, image.block);
	EXPECT_EQ(buffer.block, secondBuffer.block);
	EXPECT_EQ(memory.live.size(), 2u);
}

TEST(MemoryPools, KeepsMemoryTypesInSeparateBlocks)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const PoolAllocation a = pools.Allocate(1, ResourceTiling::Optimal, 1024, 1);
	const PoolAllocation b = pools.Allocate(2, ResourceTiling::Optimal, 1024, 1);
	EXPECT_NE(a.block, b.block);
	EXPECT_EQ(memory.live[a.block].first, 1u);
	EXPECT_EQ(memory.live[b.block].first, 2u);
}

TEST(MemoryPools, GivesLargeResourcesTheirOwnMemory)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const PoolAllocation small = pools.Allocate(0, ResourceTiling::Optimal, MemoryPools::DedicatedAbove, 256);
	const PoolAllocation large = pools.Allocate(0, ResourceTiling::Optimal, MemoryPools::DedicatedAbove + 1, 256);
	ASSERT_TRUE(small);
	ASSERT_TRUE(large);
	EXPECT_FALSE(small.dedicated);
	EXPECT_TRUE(large.dedicated);
	EXPECT_EQ(large.offset, 0u);
	EXPECT_EQ(memory.live[large.block].second, MemoryPools::DedicatedAbove + 1);
	EXPECT_EQ(memory.live[small.block].second, MemoryPools::BlockBytes);
	pools.Free(large);
	EXPECT_EQ(memory.live.count(large.block), 0u);
}

TEST(MemoryPools, OpensANewBlockWhenTheFirstIsFull)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const std::uint64_t quarter = MemoryPools::BlockBytes / 4;
	std::set<std::uint64_t> blocks;
	for (int i = 0; i < 5; ++i)
	{
		const PoolAllocation allocation = pools.Allocate(0, ResourceTiling::Linear, quarter, 256);
		ASSERT_TRUE(allocation);
		blocks.insert(allocation.block);
	}
	EXPECT_EQ(blocks.size(), 2u);
	EXPECT_EQ(pools.Block_Bytes(), 2 * MemoryPools::BlockBytes);
}

TEST(MemoryPools, CountsUsedBytesBackDownAfterFree)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const PoolAllocation a = pools.Allocate(0, ResourceTiling::Optimal, 1000, 256);
	const PoolAllocation b = pools.Allocate(0, ResourceTiling::Linear, 3000, 16);
	const PoolAllocation c = pools.Allocate(0, ResourceTiling::Optimal, MemoryPools::DedicatedAbove * 2, 256);
	EXPECT_EQ(pools.Used_Bytes(), 4000u + MemoryPools::DedicatedAbove * 2);
	pools.Free(c);
	pools.Free(a);
	pools.Free(b);
	EXPECT_EQ(pools.Used_Bytes(), 0u);
	pools.Free(b);
	EXPECT_EQ(pools.Used_Bytes(), 0u);
}

TEST(MemoryPools, KeepsOneSpareBlockAndReleasesTheRest)
{
	FakeMemory memory;
	MemoryPools pools(memory.Source());
	const std::uint64_t half = MemoryPools::BlockBytes / 2;
	std::vector<PoolAllocation> allocations;
	for (int i = 0; i < 6; ++i)
		allocations.push_back(pools.Allocate(0, ResourceTiling::Linear, half, 1));
	EXPECT_EQ(memory.live.size(), 3u);
	for (const PoolAllocation &allocation : allocations)
		pools.Free(allocation);
	EXPECT_EQ(memory.live.size(), 1u);
	EXPECT_EQ(pools.Block_Bytes(), MemoryPools::BlockBytes);
	EXPECT_EQ(pools.Used_Bytes(), 0u);
}

TEST(MemoryPools, ReleasesEverythingOnDestruction)
{
	FakeMemory memory;
	{
		MemoryPools pools(memory.Source());
		pools.Allocate(0, ResourceTiling::Linear, 1024, 1);
		pools.Allocate(0, ResourceTiling::Optimal, MemoryPools::DedicatedAbove + 1, 1);
		EXPECT_EQ(memory.live.size(), 2u);
	}
	EXPECT_TRUE(memory.live.empty());
}
}
