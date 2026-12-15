#include "GameClient/RetailButtonSet.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <string_view>

namespace
{
	AptPlace makePlace(Int depth, Int character, const char *name)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.flags = 2u | 32u;
		return p;
	}
}

TEST(RetailButtonSet, ClosedProfileEntriesIgnoreMouseAndOpenEntriesReact)
{
	AptFrame navFrame;
	navFrame.places = {
		makePlace(1, 2, "ChangeProfile"),
		makePlace(2, 2, "NewProfile"),
		makePlace(3, 2, "DeleteProfile"),
		makePlace(4, 2, "ProfileStats"),
	};
	navFrame.order = {0, 1, 2, 3};
	const AptTimeline navTimeline = AptTimeline::fromFrames({navFrame}, 33, {});

	AptFrame rootFrame;
	rootFrame.places = {makePlace(1, 1, "ProfileNav")};
	rootFrame.order = {0};
	const AptTimeline rootTimeline = AptTimeline::fromFrames({rootFrame}, 33, {});

	AptPlayer player(rootTimeline, [&](Int ch) -> const AptTimeline * {
		return ch == 1 ? &navTimeline : nullptr;
	});
	player.advance(33);

	RetailButtonSet buttons("skirmish", {
		{"ProfileNav/ChangeProfile", true, false},
		{"ProfileNav/NewProfile", true, false},
		{"ProfileNav/DeleteProfile", true, false},
		{"ProfileNav/ProfileStats", true, false},
	});
	buttons.attach(&player);

	const std::map<std::string_view, RetailButtonBox> boxes = {
		{"ProfileNav/ChangeProfile", {438.0f, 527.0f, 587.0f, 567.0f}},
		{"ProfileNav/NewProfile", {438.0f, 567.0f, 587.0f, 607.0f}},
		{"ProfileNav/DeleteProfile", {438.0f, 607.0f, 587.0f, 647.0f}},
		{"ProfileNav/ProfileStats", {438.0f, 647.0f, 587.0f, 687.0f}},
	};
	const auto bounds = [&](std::string_view path) -> RetailButtonBox {
		const auto it = boxes.find(path);
		return it == boxes.end() ? RetailButtonBox{} : it->second;
	};

	EXPECT_EQ(buttons.buttonAt(512.0f, 547.0f, bounds), "ProfileNav/ChangeProfile");

	buttons.setShown("ProfileNav/ChangeProfile", false);
	buttons.setShown("ProfileNav/NewProfile", false);
	buttons.setShown("ProfileNav/DeleteProfile", false);
	buttons.setShown("ProfileNav/ProfileStats", false);

	EXPECT_EQ(buttons.buttonAt(512.0f, 547.0f, bounds), "");
	EXPECT_EQ(buttons.buttonAt(512.0f, 587.0f, bounds), "");
	EXPECT_EQ(buttons.buttonAt(512.0f, 627.0f, bounds), "");
	EXPECT_EQ(buttons.buttonAt(512.0f, 667.0f, bounds), "");

	buttons.setShown("ProfileNav/ChangeProfile", true);
	buttons.setShown("ProfileNav/NewProfile", true);
	buttons.setShown("ProfileNav/DeleteProfile", true);
	buttons.setShown("ProfileNav/ProfileStats", true);

	EXPECT_EQ(buttons.buttonAt(512.0f, 547.0f, bounds), "ProfileNav/ChangeProfile");
	EXPECT_EQ(buttons.buttonAt(512.0f, 587.0f, bounds), "ProfileNav/NewProfile");
	EXPECT_EQ(buttons.buttonAt(512.0f, 627.0f, bounds), "ProfileNav/DeleteProfile");
	EXPECT_EQ(buttons.buttonAt(512.0f, 667.0f, bounds), "ProfileNav/ProfileStats");
}
