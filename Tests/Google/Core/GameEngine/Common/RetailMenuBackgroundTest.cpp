#include "GameClient/RetailMenuBackground.h"

#include <gtest/gtest.h>

#include <vector>

TEST(RetailMenuBackground, PlaysOnlyOnTheMainMenuAfterFadeIn)
{
	EXPECT_TRUE(RetailMenuBackground::wanted(true, "fadein"));
	EXPECT_FALSE(RetailMenuBackground::wanted(true, "fadeout"));
	EXPECT_FALSE(RetailMenuBackground::wanted(true, "off"));
	EXPECT_FALSE(RetailMenuBackground::wanted(true, ""));
	EXPECT_FALSE(RetailMenuBackground::wanted(false, "fadein"));
}

TEST(RetailMenuBackground, FindsThePictureBetweenTheLetterboxBars)
{
	constexpr int width = 4;
	constexpr int height = 6;
	std::vector<std::uint8_t> pixels(width * height * 4, 2);
	for (int y = 2; y < 5; ++y)
		pixels[y * width * 4 + 5] = 90;
	const auto rows = RetailMenuBackground::pictureRows(pixels.data(), width, height, width * 4);
	ASSERT_TRUE(rows);
	EXPECT_EQ(rows->first, 2);
	EXPECT_EQ(rows->second, 5);
	std::vector<std::uint8_t> black(width * height * 4, 0);
	EXPECT_FALSE(RetailMenuBackground::pictureRows(black.data(), width, height, width * 4));
}

TEST(RetailMenuBackground, ThePictureCoversTheWholeScreen)
{
	const RetailMenuBackground::Rect area = RetailMenuBackground::cover(1600, 900, 1024, 640, 106, 534);
	const float scale = (area.right - area.left) / 1024;
	EXPECT_NEAR(area.top + 106 * scale, 0.0f, 0.01f);
	EXPECT_NEAR(area.top + 534 * scale, 900.0f, 0.01f);
	EXPECT_LE(area.left, 0.0f);
	EXPECT_NEAR(area.left + area.right, 1600.0f, 0.01f);
}

TEST(RetailMenuBackground, ThePictureIsEveryRowAnyFrameLights)
{
	const RetailMenuBackground::Rows none;
	const auto rows = RetailMenuBackground::joined(RetailMenuBackground::joined(none, std::pair{200, 300}), std::pair{106, 280});
	ASSERT_TRUE(rows);
	EXPECT_EQ(*rows, std::make_pair(106, 300));
	EXPECT_EQ(RetailMenuBackground::joined(rows, none), rows);
}
