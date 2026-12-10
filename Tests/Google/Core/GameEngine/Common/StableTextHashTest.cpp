#include <gtest/gtest.h>

#include "Common/StableTextHash.h"

TEST(StableTextHash, MatchesKnownFnv1a32Values)
{
	EXPECT_EQ(StableTextHash(""), 0x811C9DC5u);
	EXPECT_EQ(StableTextHash("a"), 0xE40C292Cu);
	EXPECT_EQ(StableTextHash("foobar"), 0xBF9CF968u);
}

TEST(StableTextHash, HashesBytesAboveSevenBitsAsUnsigned)
{
	EXPECT_EQ(StableTextHash("\xFF"), 0x7A0B824Eu);
}

TEST(StableTextHash, SeparatesModuleTags)
{
	EXPECT_NE(StableTextHash("ModuleTag_01"), StableTextHash("ModuleTag_02"));
	EXPECT_NE(StableTextHash("ModuleTag_Draw"), StableTextHash("moduletag_draw"));
}
