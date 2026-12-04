#include "texturecpucopy.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

namespace
{
class TextureCpuCopyTest : public testing::Test
{
protected:
	void SetUp() override { TextureCpuCopies::Enable(true); }
	void TearDown() override { TextureCpuCopies::Enable(false); }
};

TEST_F(TextureCpuCopyTest, KeepsOnlyTeamColourTexturesWhileEnabled)
{
	EXPECT_TRUE(TextureCpuCopies::Wanted("ZHCA_Banner.tga", 4));
	EXPECT_TRUE(TextureCpuCopies::Wanted("zhcd_cape.tga", 2));
	EXPECT_FALSE(TextureCpuCopies::Wanted("zhcd_cape.tga", 1));
	EXPECT_FALSE(TextureCpuCopies::Wanted("rjsky10.tga", 4));
	EXPECT_FALSE(TextureCpuCopies::Wanted("zh", 4));
	TextureCpuCopies::Enable(false);
	EXPECT_FALSE(TextureCpuCopies::Wanted("ZHCA_Banner.tga", 4));
}

TEST_F(TextureCpuCopyTest, CopiesRowsWithoutThePitchPadding)
{
	std::vector<std::uint8_t> locked(3 * 16, 0xee);
	for (unsigned row = 0; row < 3; ++row)
		for (unsigned byte = 0; byte < 8; ++byte)
			locked[row * 16 + byte] = static_cast<std::uint8_t>(row * 8 + byte);
	const auto before = TextureCpuCopies::Counts().kept;
	TextureCpuCopies::Keep("ZHCa_Test.tga", 2, 3, 21, 4, locked.data(), 16);
	EXPECT_EQ(TextureCpuCopies::Counts().kept, before + 1);
	const TextureCpuCopy *copy = TextureCpuCopies::Find("zhca_test.TGA", 2, 3, 21);
	ASSERT_NE(copy, nullptr);
	EXPECT_EQ(copy->pitch, 8u);
	ASSERT_EQ(copy->bytes.size(), 24u);
	for (std::size_t i = 0; i < copy->bytes.size(); ++i)
		EXPECT_EQ(copy->bytes[i], i);
	EXPECT_EQ(TextureCpuCopies::Find("zhca_test.tga", 4, 3, 21), nullptr);
	EXPECT_EQ(TextureCpuCopies::Find("zhca_test.tga", 2, 3, 26), nullptr);
}

TEST_F(TextureCpuCopyTest, ForgetsEverythingWhenDisabled)
{
	std::vector<std::uint8_t> locked(16);
	TextureCpuCopies::Keep("zhca_gone.tga", 2, 2, 21, 4, locked.data(), 8);
	ASSERT_NE(TextureCpuCopies::Find("zhca_gone.tga", 2, 2, 21), nullptr);
	TextureCpuCopies::Enable(false);
	TextureCpuCopies::Enable(true);
	EXPECT_EQ(TextureCpuCopies::Find("zhca_gone.tga", 2, 2, 21), nullptr);
}
}
