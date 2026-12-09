#include "Common/UserDataPath.h"

#include <gtest/gtest.h>

TEST(UserDataPath, MacUsesXdgWhenSet)
{
	EXPECT_EQ(UserDataPath::forMac("/Users/a", "/x"), "/x/GeneralsX/GeneralsZH");
}

TEST(UserDataPath, MacFallsBackToApplicationSupport)
{
	const std::string expected = "/Users/a/Library/Application Support/GeneralsX/GeneralsZH";
	EXPECT_EQ(UserDataPath::forMac("/Users/a", nullptr), expected);
	EXPECT_EQ(UserDataPath::forMac("/Users/a", ""), expected);
}

TEST(UserDataPath, MacWithoutHomeIsEmpty)
{
	EXPECT_TRUE(UserDataPath::forMac(nullptr, nullptr).empty());
}
