#include "GameLogic/SceneManifest.h"

#include <gtest/gtest.h>

#include <sstream>
#include <string>

namespace
{
std::vector<SceneEntry> parse(const std::string& text, std::string& error)
{
	std::istringstream stream(text);
	return SceneManifest::parse(stream, error);
}

const char* const FULL = "a\t/maps/a.map\t/cmd/a.txt\tslot0.faction=X\t7\t120\t/rows/a.tsv\t30\tfeature-40.sav\t600\n";
const char* const BARE = "b\t/maps/b.map\t/cmd/b.txt\t-\t0\t80\t-\t-\t-\t-\n";

TEST(SceneManifest, ReadsEveryColumn)
{
	std::string error;
	const auto scenes = parse(FULL, error);

	ASSERT_TRUE(error.empty()) << error;
	ASSERT_EQ(scenes.size(), 1u);
	EXPECT_EQ(scenes[0].id, "a");
	EXPECT_EQ(scenes[0].mapPath, "/maps/a.map");
	EXPECT_EQ(scenes[0].commandsPath, "/cmd/a.txt");
	EXPECT_EQ(scenes[0].setup, "slot0.faction=X");
	EXPECT_EQ(scenes[0].seed, 7);
	EXPECT_EQ(scenes[0].endFrame, 120u);
	EXPECT_EQ(scenes[0].rowsPath, "/rows/a.tsv");
	EXPECT_EQ(scenes[0].maxBuildFrames, 30u);
	EXPECT_EQ(scenes[0].loadSave, "feature-40.sav");
}

TEST(SceneManifest, DashMeansNone)
{
	std::string error;
	const auto scenes = parse(BARE, error);

	ASSERT_TRUE(error.empty()) << error;
	ASSERT_EQ(scenes.size(), 1u);
	EXPECT_EQ(scenes[0].setup, "");
	EXPECT_EQ(scenes[0].rowsPath, "");
	EXPECT_EQ(scenes[0].loadSave, "");
	EXPECT_EQ(scenes[0].maxBuildFrames, 0u);
}

TEST(SceneManifest, StripsCarriageReturnsAndSkipsEmptyLines)
{
	std::string error;
	const auto scenes = parse("\r\na\t/m\t/c\t-\t1\t2\t-\t-\t-\t60\r\n\n", error);

	ASSERT_TRUE(error.empty()) << error;
	ASSERT_EQ(scenes.size(), 1u);
	EXPECT_EQ(scenes[0].endFrame, 2u);
}

TEST(SceneManifest, RejectsAMissingColumn)
{
	std::string error;
	const auto scenes = parse(std::string(BARE) + "c\t/m\t/c\t-\t1\t2\t-\t-\t60\n", error);

	EXPECT_TRUE(scenes.empty());
	EXPECT_EQ(error, "manifest line 2");
}

TEST(SceneManifest, RejectsAnExtraColumn)
{
	std::string error;
	const auto scenes = parse("c\t/m\t/c\t-\t1\t2\t-\t-\t-\t60\textra\n", error);

	EXPECT_TRUE(scenes.empty());
	EXPECT_EQ(error, "manifest line 1");
}

TEST(SceneManifest, RejectsANonNumericFrame)
{
	std::string error;
	const auto scenes = parse("c\t/m\t/c\t-\t1\tsoon\t-\t-\t-\t60\n", error);

	EXPECT_TRUE(scenes.empty());
	EXPECT_EQ(error, "manifest line 1");
}

TEST(SceneManifest, RejectsAMissingMap)
{
	std::string error;
	const auto scenes = parse("c\t-\t/c\t-\t1\t2\t-\t-\t-\t60\n", error);

	EXPECT_TRUE(scenes.empty());
	EXPECT_EQ(error, "manifest line 1");
}
}
