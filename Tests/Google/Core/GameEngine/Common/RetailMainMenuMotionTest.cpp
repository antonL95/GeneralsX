#include "GameClient/RetailMainMenuMotion.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace
{
	constexpr Int Reveal = 0;
	constexpr Int Over = 1;
	constexpr Int RollOut = 2;
	constexpr Int Down = 3;
	constexpr Int Release = 4;
	constexpr Int Disabled = 5;
	constexpr Int Hidden = 6;

	AptPlace place(Int depth, Int character, const char *name)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.flags = 2u | 4u | 32u;
		return p;
	}

	void add(AptFrame &frame, const AptPlace &p)
	{
		frame.order.push_back(static_cast<Int>(frame.places.size()));
		frame.places.push_back(p);
	}

	void stop(AptFrame &frame)
	{
		AptAction action;
		action.kind = AptAction::Kind::Stop;
		frame.actions.push_back(action);
	}

	AptTimeline buttonClip()
	{
		std::vector<AptFrame> frames(7);
		for (AptFrame &frame : frames)
			stop(frame);
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33,
			{{"_reveal", Reveal}, {"_over", Over}, {"_rollOut", RollOut}, {"_down", Down}, {"_release", Release},
				{"_disabled", Disabled}, {"_hidden", Hidden}});
		timeline.setMovieName("menu");
		return timeline;
	}

	AptTimeline columnClip()
	{
		std::vector<AptFrame> frames(3);
		add(frames[0], place(1, 2, "OpenButton"));
		stop(frames[0]);
		add(frames[1], place(2, 2, "Skirmish"));
		add(frames[1], place(3, 2, "WarOfTheRing"));
		stop(frames[1]);
		frames[2].removals = {2, 3};
		frames[2].order = {~0, ~1};
		stop(frames[2]);
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33, {{"_hide", 0}, {"_show", 1}, {"_close", 2}});
		timeline.setMovieName("menu");
		return timeline;
	}

	struct Menu
	{
		AptTimeline button = buttonClip();
		AptTimeline column = columnClip();
		AptTimeline root;
		std::unique_ptr<AptPlayer> player;
		RetailMainMenuMotion motion;

		Menu()
		{
			std::vector<AptFrame> frames(1);
			add(frames[0], place(1, 1, "SoloPlayNav"));
			stop(frames[0]);
			root = AptTimeline::fromFrames(frames, 33, {});
			root.setMovieName("menu");
			player = std::make_unique<AptPlayer>(root, [this](Int character) -> const AptTimeline * {
				return character == 1 ? &column : (character == 2 ? &button : nullptr);
			});
			player->step();
			motion.attach(player.get());
		}

		static RetailMainMenuBox bounds(std::string_view path)
		{
			if (path == "SoloPlayNav/OpenButton")
				return {0, 0, 100, 50};
			if (path == "SoloPlayNav/Skirmish")
				return {100, 0, 200, 50};
			if (path == "SoloPlayNav/WarOfTheRing")
				return {100, 50, 200, 100};
			return {};
		}

		void tick(bool closing = false)
		{
			player->step();
			motion.update(bounds, closing);
			player->step();
		}

		Int frame(const char *path) const { return player->frameOf(path); }
	};
}

TEST(RetailMainMenuMotion, HoveringTheOpenButtonShowsItsColumnAndLeavingTheStripClosesIt)
{
	Menu menu;
	menu.tick();
	EXPECT_TRUE(menu.motion.openColumn().empty());

	menu.motion.setPointer(10, 10);
	menu.tick();
	EXPECT_EQ(menu.motion.openColumn(), "SoloPlayNav");
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav"), 1);

	menu.motion.setPointer(150, 400);
	menu.tick();
	EXPECT_EQ(menu.motion.openColumn(), "SoloPlayNav");

	menu.motion.setPointer(500, 400);
	menu.tick();
	EXPECT_TRUE(menu.motion.openColumn().empty());
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav"), 2);
}

TEST(RetailMainMenuMotion, ButtonsPlayOverPressReleaseAndRollOutSegments)
{
	Menu menu;
	menu.motion.setPointer(10, 10);
	menu.tick();
	menu.tick();

	menu.motion.setPointer(150, 10);
	menu.tick();
	EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/Skirmish"), RetailMainMenuButtonState::Over);
	EXPECT_EQ(menu.frame("SoloPlayNav/Skirmish"), Over);

	menu.motion.setPressed(true);
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav/Skirmish"), Down);

	menu.motion.setPressed(false);
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav/Skirmish"), Release);

	menu.motion.setPointer(150, 200);
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav/Skirmish"), RollOut);
}

TEST(RetailMainMenuMotion, UnavailableButtonsStayDisabledAndIgnoreTheOverState)
{
	Menu menu;
	menu.motion.setPointer(10, 10);
	menu.tick();
	menu.tick();
	EXPECT_EQ(menu.frame("SoloPlayNav/WarOfTheRing"), Disabled);

	menu.motion.setPointer(150, 60);
	menu.tick();
	EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/WarOfTheRing"), RetailMainMenuButtonState::Disabled);
	EXPECT_EQ(menu.frame("SoloPlayNav/WarOfTheRing"), Disabled);
}

TEST(RetailMainMenuMotion, ASpriteThatHidesItselfStaysInTheDisplayListMarkedHidden)
{
	std::vector<AptFrame> hit(1);
	add(hit[0], place(1, 9, ""));
	hit[0].hidesSelf = true;
	AptTimeline hitClip = AptTimeline::fromFrames(hit, 33, {});
	std::vector<AptFrame> frames(1);
	add(frames[0], place(1, 1, "hit"));
	add(frames[0], place(2, 9, "art"));
	AptTimeline root = AptTimeline::fromFrames(frames, 33, {});
	AptPlayer player(root, [&hitClip](Int character) -> const AptTimeline * { return character == 1 ? &hitClip : nullptr; });
	player.step();

	std::map<std::string, bool> hidden;
	for (const AptResolved &placement : player.displayList())
		hidden[placement.instancePath] = placement.hidden;
	EXPECT_TRUE(hidden.at("hit"));
	EXPECT_TRUE(hidden.at("hit/@1"));
	EXPECT_FALSE(hidden.at("art"));
}

TEST(RetailMainMenuMotion, KeyboardFocusOpensTheColumnAndClosingAScreenClosesIt)
{
	Menu menu;
	menu.motion.setFocus("SoloPlayNav/Skirmish");
	menu.tick();
	EXPECT_EQ(menu.motion.openColumn(), "SoloPlayNav");
	menu.tick();
	EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/Skirmish"), RetailMainMenuButtonState::Over);

	menu.tick(true);
	EXPECT_TRUE(menu.motion.openColumn().empty());
}

TEST(RetailMainMenuMotion, LeavingClosesTheOpenColumnAndHidesEveryButton)
{
	Menu menu;
	menu.motion.setPointer(10, 10);
	menu.tick();
	menu.tick();
	ASSERT_EQ(menu.motion.openColumn(), "SoloPlayNav");

	menu.motion.leave();
	menu.player->step();
	EXPECT_TRUE(menu.motion.openColumn().empty());
	EXPECT_EQ(menu.frame("SoloPlayNav"), 2);
	EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/OpenButton"), RetailMainMenuButtonState::Hidden);
}
