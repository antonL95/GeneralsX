#include <gtest/gtest.h>

#include "DynamicBufferLimits.h"

TEST(DynamicBufferLimitsTest, FitsAt16Bit)
{
	EXPECT_TRUE(DynamicBufferLimits::fits(65535));
	EXPECT_FALSE(DynamicBufferLimits::fits(65536));
}

TEST(DynamicBufferLimitsTest, OneChunkUpToLimit)
{
	EXPECT_EQ(DynamicBufferLimits::triangleChunkCount(21845), 1u);
	EXPECT_EQ(DynamicBufferLimits::triangleChunkCount(21846), 2u);
}

TEST(DynamicBufferLimitsTest, ChunksLargestAotRMesh)
{
	EXPECT_EQ(DynamicBufferLimits::triangleChunkCount(83056), 4u);
	auto last = DynamicBufferLimits::triangleChunk(3, 83056);
	EXPECT_EQ(last.first, 65535u);
	EXPECT_EQ(last.count, 17521u);
}

TEST(DynamicBufferLimitsTest, ZeroTrianglesNoChunk)
{
	EXPECT_EQ(DynamicBufferLimits::triangleChunkCount(0), 0u);
}

TEST(DynamicBufferLimitsTest, ChunksCoverEveryTriangleOnce)
{
	const uint32_t total = 249168u / 3u;
	const uint32_t chunks = DynamicBufferLimits::triangleChunkCount(total);
	uint32_t sum = 0;
	for (uint32_t i = 0; i < chunks; ++i)
	{
		const auto chunk = DynamicBufferLimits::triangleChunk(i, total);
		EXPECT_EQ(chunk.first, i * DynamicBufferLimits::MAX_TRIANGLES_PER_CHUNK);
		EXPECT_GT(chunk.count, 0u);
		EXPECT_LE(chunk.count, DynamicBufferLimits::MAX_TRIANGLES_PER_CHUNK);
		sum += chunk.count;
	}
	EXPECT_EQ(sum, total);
}

TEST(DynamicBufferLimitsTest, SortingRequestAppendsWhenRoomRemains)
{
	const auto start = DynamicBufferLimits::sortingStart(1000, 65535, 2000);
	ASSERT_TRUE(start.has_value());
	EXPECT_EQ(*start, 1000u);
}

TEST(DynamicBufferLimitsTest, SortingRequestRestartsFullArrayInsteadOfRefusing)
{
	const auto start = DynamicBufferLimits::sortingStart(60000, 65535, 65535);
	ASSERT_TRUE(start.has_value());
	EXPECT_EQ(*start, 0u);
}

TEST(DynamicBufferLimitsTest, SortingRequestFillsArrayExactly)
{
	const auto start = DynamicBufferLimits::sortingStart(65000, 65535, 535);
	ASSERT_TRUE(start.has_value());
	EXPECT_EQ(*start, 65000u);
}

TEST(DynamicBufferLimitsTest, SortingRequestRefusesBatchAboveLimit)
{
	EXPECT_FALSE(DynamicBufferLimits::sortingStart(0, 65535, 65536).has_value());
}

TEST(DynamicBufferLimitsTest, ParticleBatchesSplitIntoSortingRequestsThatFit)
{
	uint32_t offset = 0;
	uint32_t restarts = 0;
	for (int batch = 0; batch < 40; ++batch)
	{
		const auto start = DynamicBufferLimits::sortingStart(offset, 65535, 65535);
		ASSERT_TRUE(start.has_value());
		if (*start == 0 && offset != 0)
			++restarts;
		offset = *start + 65535;
	}
	EXPECT_EQ(restarts, 39u);
}
