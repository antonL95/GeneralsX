#include <cstring>
#include <gtest/gtest.h>

#include "W3dNameCopy.h"

TEST(W3dNameCopyTest, SixteenCharactersWithoutNulKeepAll)
{
	char src[16];
	std::memset(src, 'A', 16);
	char dst[17];
	w3dNameCopy(dst, src);
	EXPECT_EQ(std::strlen(dst), 16u);
}

TEST(W3dNameCopyTest, ShortNameStopsAtNul)
{
	char src[16] = "BONE";
	char dst[17];
	w3dNameCopy(dst, src);
	EXPECT_STREQ(dst, "BONE");
}

TEST(W3dNameCopyTest, LengthNeverReadsPastField)
{
	char src[16];
	std::memset(src, 'B', 16);
	EXPECT_EQ(w3dNameLength(src), 16u);
}
