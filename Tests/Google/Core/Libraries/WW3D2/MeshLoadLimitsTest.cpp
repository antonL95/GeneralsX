#include <gtest/gtest.h>

#include "MeshLoadLimits.h"

TEST(MeshLoadLimitsTest, AcceptsLargestAotRMesh)
{
	EXPECT_TRUE(MeshLoadLimits::vertexCountFits(58519));
}

TEST(MeshLoadLimitsTest, AcceptsExactly16Bit)
{
	EXPECT_TRUE(MeshLoadLimits::vertexCountFits(65535));
}

TEST(MeshLoadLimitsTest, RefusesVertexCountAbove16Bit)
{
	EXPECT_FALSE(MeshLoadLimits::vertexCountFits(65536));
}

TEST(MeshLoadLimitsTest, RefusesTriangleIndexPastVertexCount)
{
	EXPECT_FALSE(MeshLoadLimits::triangleFits(0, 1, 3, 3));
	EXPECT_TRUE(MeshLoadLimits::triangleFits(0, 1, 2, 3));
}

TEST(MeshLoadLimitsTest, RefusesIndexThatWouldTruncate)
{
	EXPECT_FALSE(MeshLoadLimits::triangleFits(0, 1, 65536, 70000));
}
