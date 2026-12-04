#include "Common/RetailFileLayers.h"

#include <algorithm>
#include <array>
#include <gtest/gtest.h>
#include <map>
#include <optional>
#include <set>
#include <string>

TEST(RetailFileLayers, ArchiveOrderUsesAsciiPunctuationAndIgnoresCase)
{
	std::array<std::string_view, 6> names = {
		"Textures.big", "_patch.big", "W3D.BIG", "!timer.big", "base.BIG", "#mod.big"
	};
	std::sort(names.begin(), names.end(), RetailFileLayers::archiveNameLess);
	const std::array<std::string_view, 6> expected = {
		"!timer.big", "#mod.big", "_patch.big", "base.BIG", "Textures.big", "W3D.BIG"
	};
	EXPECT_EQ(names, expected);
}

TEST(RetailFileLayers, ArchiveNamesWithIdenticalFoldsUseByteOrder)
{
	EXPECT_TRUE(RetailFileLayers::archiveNameLess("Same.BIG", "same.big"));
	EXPECT_FALSE(RetailFileLayers::archiveNameLess("same.big", "Same.BIG"));
	EXPECT_FALSE(RetailFileLayers::archiveNameLess("same.big", "same.big"));
}

namespace
{
using RetailFileLayers::Layer;

struct FakeLayers
{
	std::map<Layer, std::set<std::string>> files;

	std::optional<Layer> resolve(const std::string& path, bool modMounted) const
	{
		return RetailFileLayers::resolve([&](Layer layer) {
			const auto found = files.find(layer);
			return found != files.end() && found->second.count(path) != 0;
		}, modMounted);
	}
};

FakeLayers aotrLikeLayers()
{
	FakeLayers layers;
	layers.files[Layer::ModLoose] = {"data/ini/gamedata.ini", "data/ini/default/water.ini", "data/ini/weapon.ini"};
	layers.files[Layer::ModArchives] = {"data/ini/modonly.ini"};
	layers.files[Layer::GameArchives] = {"data/ini/gamedata.ini", "data/ini/weapon.ini", "data/ini/modonly.ini",
		"data/ini/default/gamedata.ini"};
	layers.files[Layer::Loose] = {"data/ini/weapon.ini"};
	return layers;
}
}

TEST(RetailFileLayers, FilesReadBeforeTheModMountComeFromTheGameLayers)
{
	const FakeLayers layers = aotrLikeLayers();
	EXPECT_EQ(layers.resolve("data/ini/gamedata.ini", false), Layer::GameArchives);
	EXPECT_EQ(layers.resolve("data/ini/modonly.ini", false), Layer::GameArchives);
	EXPECT_EQ(layers.resolve("data/ini/weapon.ini", false), Layer::Loose);
	EXPECT_EQ(layers.resolve("data/ini/default/water.ini", false), std::nullopt);
}

TEST(RetailFileLayers, FilesReadAfterTheModMountPreferTheModLayers)
{
	const FakeLayers layers = aotrLikeLayers();
	EXPECT_EQ(layers.resolve("data/ini/gamedata.ini", true), Layer::ModLoose);
	EXPECT_EQ(layers.resolve("data/ini/modonly.ini", true), Layer::ModArchives);
	EXPECT_EQ(layers.resolve("data/ini/weapon.ini", true), Layer::ModLoose);
	EXPECT_EQ(layers.resolve("data/ini/default/water.ini", true), Layer::ModLoose);
	EXPECT_EQ(layers.resolve("data/ini/default/gamedata.ini", true), Layer::GameArchives);
}

TEST(RetailFileLayers, LooseLayersOutrankArchivesInBothPhases)
{
	FakeLayers layers;
	layers.files[Layer::LanguageLoose] = {"a.ini"};
	layers.files[Layer::Loose] = {"a.ini", "b.ini"};
	layers.files[Layer::ModArchives] = {"a.ini", "b.ini"};
	layers.files[Layer::GameArchives] = {"a.ini", "b.ini"};
	for (const bool mounted : {false, true})
	{
		EXPECT_EQ(layers.resolve("a.ini", mounted), Layer::LanguageLoose);
		EXPECT_EQ(layers.resolve("b.ini", mounted), Layer::Loose);
	}
}

TEST(RetailFileLayers, OnlyTheModLayersWaitForTheMount)
{
	for (const Layer layer : RetailFileLayers::searchOrder)
	{
		const bool modLayer = layer == Layer::ModLoose || layer == Layer::ModArchives;
		EXPECT_TRUE(RetailFileLayers::isVisible(layer, true));
		EXPECT_EQ(RetailFileLayers::isVisible(layer, false), !modLayer);
	}
}
