#include "GameClient/UiResolutionFit.h"

#include <gtest/gtest.h>

using UiResolution::UiSize;
using UiResolution::fitInside;

TEST(UiResolutionFit, ShrinksToTheDrawable)
{
	EXPECT_EQ(fitInside({2880, 1620}, {2560, 1440}), (UiSize{2560, 1440}));
}

TEST(UiResolutionFit, KeepsASizeThatFits)
{
	EXPECT_EQ(fitInside({2880, 1620}, {3600, 2260}), (UiSize{2880, 1620}));
}

TEST(UiResolutionFit, KeepsTheAspectRatioInAWiderDrawable)
{
	EXPECT_EQ(fitInside({1920, 1080}, {1600, 1200}), (UiSize{1600, 900}));
}

TEST(UiResolutionFit, RoundsOddResultsDownToEven)
{
	const UiSize fitted = fitInside({1000, 563}, {501, 400});
	EXPECT_EQ(fitted.w % 2, 0);
	EXPECT_EQ(fitted.h % 2, 0);
}
