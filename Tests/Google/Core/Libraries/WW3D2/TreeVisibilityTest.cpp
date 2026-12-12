#include <gtest/gtest.h>

#include "treevisibility.h"

namespace
{
TreeCullView viewAt(float x, float y, float z)
{
	TreeCullView view = {};
	view.matrix[0] = 1.0f;
	view.matrix[5] = 1.0f;
	view.matrix[10] = 1.0f;
	view.matrix[3] = x;
	view.matrix[7] = y;
	view.matrix[11] = z;
	return view;
}
}

TEST(TreeVisibilityTest, SameViewIsCovered)
{
	EXPECT_TRUE(treeCullViewCovers(viewAt(1, 2, 3), viewAt(1, 2, 3), 0.0f));
}

TEST(TreeVisibilityTest, TranslationWithinThePadIsCovered)
{
	EXPECT_TRUE(treeCullViewCovers(viewAt(0, 0, 0), viewAt(30, 40, 0), 50.0f));
	EXPECT_FALSE(treeCullViewCovers(viewAt(0, 0, 0), viewAt(30, 40, 0), 49.0f));
}

TEST(TreeVisibilityTest, RotationCostsPadInProportionToDepth)
{
	TreeCullView rotated = viewAt(0, 0, 0);
	rotated.depth = 1000.0f;
	TreeCullView reference = rotated;
	rotated.matrix[1] = 0.0001f;
	EXPECT_TRUE(treeCullViewCovers(reference, rotated, 0.2f));
	EXPECT_FALSE(treeCullViewCovers(reference, rotated, 0.05f));
}

TEST(TreeVisibilityTest, LargeRotationIsNotCovered)
{
	TreeCullView rotated = viewAt(0, 0, 0);
	rotated.depth = 1000.0f;
	TreeCullView reference = rotated;
	rotated.matrix[1] = 0.1f;
	EXPECT_FALSE(treeCullViewCovers(reference, rotated, 50.0f));
}

TEST(TreeVisibilityTest, ChangedFieldOfViewIsNotCovered)
{
	TreeCullView changed = viewAt(0, 0, 0);
	TreeCullView reference = changed;
	changed.horizontalFov = 1.0f;
	EXPECT_FALSE(treeCullViewCovers(reference, changed, 1000.0f));
}

TEST(TreeVisibilityTest, SlowSlideNeedsFewRefreshes)
{
	TreeCullView reference = viewAt(0, 0, 0);
	int refreshes = 0;
	for (int frame = 0; frame < 100; frame++) {
		const TreeCullView current = viewAt(static_cast<float>(frame) * 2.0f, 0, 0);
		if (!treeCullViewCovers(reference, current, 40.0f)) {
			reference = current;
			refreshes++;
		}
	}
	EXPECT_LE(refreshes, 5);
	EXPECT_GE(refreshes, 1);
}
