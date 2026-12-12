#include <gtest/gtest.h>

#include "meshsortrule.h"

TEST(MeshSortRuleTest, BlendWithoutAlphaTestSetsTheSortFlag)
{
	EXPECT_TRUE(blendRequiresSortFlag(true, false));
}

TEST(MeshSortRuleTest, AlphaTestedBlendDoesNotSetTheSortFlag)
{
	EXPECT_FALSE(blendRequiresSortFlag(true, true));
}

TEST(MeshSortRuleTest, OpaqueNeverSetsTheSortFlag)
{
	EXPECT_FALSE(blendRequiresSortFlag(false, false));
	EXPECT_FALSE(blendRequiresSortFlag(false, true));
}

TEST(MeshSortRuleTest, AlphaTestedShaderBlendIsNotSorted)
{
	const RetailMeshSortInputs in = {false, false, true, true, true, false};
	EXPECT_FALSE(retailMeshNeedsSorting(in));
}

TEST(MeshSortRuleTest, AlphaTestedShaderBlendThatFadesIsSorted)
{
	const RetailMeshSortInputs in = {false, false, true, true, true, true};
	EXPECT_TRUE(retailMeshNeedsSorting(in));
}

TEST(MeshSortRuleTest, PlainBlendIsSorted)
{
	const RetailMeshSortInputs in = {false, false, true, true, false, false};
	EXPECT_TRUE(retailMeshNeedsSorting(in));
}

TEST(MeshSortRuleTest, AdditiveBlendWithoutFlagIsNotSorted)
{
	const RetailMeshSortInputs in = {false, true, true, true, false, false};
	EXPECT_FALSE(retailMeshNeedsSorting(in));
}

TEST(MeshSortRuleTest, SortFlagAlwaysSorts)
{
	const RetailMeshSortInputs in = {true, false, false, false, true, false};
	EXPECT_TRUE(retailMeshNeedsSorting(in));
}

TEST(MeshSortRuleTest, OpaqueIsNotSorted)
{
	const RetailMeshSortInputs in = {false, false, false, false, false, false};
	EXPECT_FALSE(retailMeshNeedsSorting(in));
}
