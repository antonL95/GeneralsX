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
			if (path == "SoloPlayNav")
				return {0, -800, 200, 800};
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

namespace
{
	constexpr Int Plate = 7;
	constexpr Int HitButton = 8;

	AptTimeline hitButtonClip()
	{
		std::vector<AptFrame> frames(7);
		for (AptFrame &frame : frames)
			stop(frame);
		add(frames[0], place(1, Plate, ""));
		add(frames[0], place(17, HitButton, "bttn"));
		frames[1].removals = {1};
		frames[1].order = {~0};
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33,
			{{"_reveal", Reveal}, {"_over", Over}, {"_rollOut", RollOut}, {"_down", Down}, {"_release", Release},
				{"_disabled", Disabled}, {"_hidden", Hidden}});
		timeline.setMovieName("menu");
		return timeline;
	}

	AptTimeline hitColumnClip()
	{
		std::vector<AptFrame> frames(2);
		add(frames[0], place(64, 5, "OpenButton"));
		add(frames[0], place(108, HitButton, ""));
		stop(frames[0]);
		frames[1].removals = {108};
		frames[1].order = {~0};
		add(frames[1], place(1, 9, ""));
		add(frames[1], place(3, 6, ""));
		add(frames[1], place(7, 2, "Skirmish"));
		stop(frames[1]);
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33, {{"_hide", 0}, {"_show", 1}});
		timeline.setMovieName("menu");
		return timeline;
	}

	AptTimeline openButtonClip()
	{
		std::vector<AptFrame> frames(7);
		for (AptFrame &frame : frames)
			stop(frame);
		add(frames[0], place(1, Plate, ""));
		frames[1].removals = {1};
		frames[1].order = {~0};
		AptTimeline timeline = AptTimeline::fromFrames(frames, 33,
			{{"_reveal", Reveal}, {"_over", Over}, {"_rollOut", RollOut}, {"_down", Down}, {"_release", Release},
				{"_disabled", Disabled}, {"_hidden", Hidden}});
		timeline.setMovieName("menu");
		return timeline;
	}

	struct HitMenu
	{
		AptTimeline button = hitButtonClip();
		AptTimeline opener = openButtonClip();
		AptTimeline column = hitColumnClip();
		AptTimeline root;
		std::unique_ptr<AptPlayer> player;
		RetailMainMenuMotion motion;

		HitMenu()
		{
			std::vector<AptFrame> frames(1);
			add(frames[0], place(1, 1, "SoloPlayNav"));
			stop(frames[0]);
			root = AptTimeline::fromFrames(frames, 33, {});
			root.setMovieName("menu");
			player = std::make_unique<AptPlayer>(root, [this](Int character) -> const AptTimeline * {
				switch (character)
				{
					case 1: return &column;
					case 2: return &button;
					case 5: return &opener;
					default: return nullptr;
				}
			});
			player->step();
			motion.attach(player.get());
		}

		RetailMainMenuBox bounds(std::string_view path) const
		{
			return RetailButtonSet::hitArea(player->displayList(), path,
				[](const AptResolved &p) -> std::optional<RetailButtonBox> {
					const Real x = p.instancePath.starts_with("SoloPlayNav/Skirmish") ? 200.0f : 0.0f;
					if (p.character == HitButton)
						return RetailButtonBox{x - 85, -25, x + 85, 25};
					if (p.character == 6)
						return RetailButtonBox{-85, -800, 286, 800};
					if (p.character == 9)
						return RetailButtonBox{-2000, -1000, 2000, 1000};
					return std::nullopt;
				});
		}

		void tick()
		{
			player->step();
			motion.update([this](std::string_view path) { return bounds(path); }, false);
			player->step();
		}
	};
}

TEST(RetailMainMenuMotion, AStillPointerKeepsTheButtonHoveredAcrossItsOverLabel)
{
	HitMenu menu;
	menu.motion.setPointer(10, 10);
	for (Int i = 0; i < 4; ++i)
		menu.tick();
	menu.motion.setPointer(200, 0);
	for (Int i = 0; i < 6; ++i)
	{
		menu.tick();
		EXPECT_EQ(menu.motion.hovered(), "SoloPlayNav/Skirmish") << i;
		EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/Skirmish"), RetailMainMenuButtonState::Over) << i;
	}
	EXPECT_EQ(menu.player->frameOf("SoloPlayNav/Skirmish"), Over);
}

TEST(RetailMainMenuMotion, AStillPointerOnTheOpenButtonKeepsItsColumnOpenAndTheButtonLit)
{
	HitMenu menu;
	menu.motion.setPointer(10, 10);
	for (Int i = 0; i < 8; ++i)
	{
		menu.tick();
		EXPECT_EQ(menu.motion.openColumn(), "SoloPlayNav") << i;
		EXPECT_EQ(menu.motion.stateOf("SoloPlayNav/OpenButton"), RetailMainMenuButtonState::Over) << i;
	}
	menu.motion.setPointer(285, 700);
	menu.tick();
	EXPECT_EQ(menu.motion.openColumn(), "SoloPlayNav");
	menu.motion.setPointer(287, 0);
	menu.tick();
	EXPECT_TRUE(menu.motion.openColumn().empty());
}

TEST(RetailMainMenuMotion, AButtonWithoutItsOwnHitShapeUsesTheOneHitButtonBesideIt)
{
	const auto at = [](const char *instancePath, const char *depthPath, Int character) {
		AptResolved placement;
		placement.instancePath = instancePath;
		placement.depthPath = depthPath;
		placement.character = character;
		return placement;
	};
	const std::vector<AptResolved> list{at("ProfileNav", "4", 1), at("ProfileNav/ProfileButton", "4/79", 2),
		at("ProfileNav/ProfileButton/@1", "4/79/1", 7), at("ProfileNav/bttn", "4/95", HitButton)};
	const RetailButtonBox area = RetailButtonSet::hitArea(list, "ProfileNav/ProfileButton",
		[](const AptResolved &p) -> std::optional<RetailButtonBox> {
			if (p.character != HitButton)
				return std::nullopt;
			return RetailButtonBox{-74, -20, 96, 31};
		});
	EXPECT_TRUE(area.valid());
	EXPECT_EQ(area.right, 96.0f);
}

TEST(RetailMainMenuMotion, EveryCaptionIsTheMoviesOwnTextVariable)
{
	const std::map<std::string, std::string> variables{
		{"SoloPlayNav/OpenButton", "$SoloPlay"},
		{"SoloPlayNav/Skirmish", "$Skirmish"},
		{"SoloPlayNav/WarOfTheRing", "$WarOfTheRing"},
		{"SoloPlayNav/Expansion1Campaign", "$Expansion1Campaign"},
		{"SoloPlayNav/BonusCampaign", "$PlayAgain"},
		{"SoloPlayNav/LoadGame", "$MainMenuLoadGame"},
		{"MultiPlayNav/OpenButton", "$Multiplayer"},
		{"MultiPlayNav/Online", "$Online"},
		{"MultiPlayNav/LocalNetwork", "$Network"},
		{"MultiPlayNav/Replay", "$Replays"},
		{"OptionsNav/OpenButton", "$Options"},
		{"OptionsNav/Settings", "$Settings"},
		{"OptionsNav/AdvancedSettings", "$AdvancedSettings"},
		{"OptionsNav/Credits", "$Credits"},
		{"MyHeroes", "$MyHeroes"},
		{"QuitMainMenu", "$Quit"},
	};
	ASSERT_EQ(RetailMainMenuMotion::Buttons.size(), variables.size());
	for (const RetailMainMenuButton &button : RetailMainMenuMotion::Buttons)
	{
		const auto variable = variables.find(std::string(button.path));
		ASSERT_NE(variable, variables.end()) << button.path;
		const std::string table = button.path == "SoloPlayNav/BonusCampaign" ? "GUI:" : "APT:";
		EXPECT_EQ(std::string(button.caption), table + variable->second.substr(1)) << button.path;
	}
}
