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
