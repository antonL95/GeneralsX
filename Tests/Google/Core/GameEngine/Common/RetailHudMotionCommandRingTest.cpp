#include "GameClient/RetailCommandRingMotion.h"
#include "GameClient/UiMotion.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace
{
	AptPlace place(Int depth, Int character, const char *name, Real tx = 0)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.translate[0] = tx;
		p.flags = 2u | 4u | 8u | (name[0] ? 32u : 0u);
		return p;
	}

	AptAction action(AptAction::Kind kind, const char *name = "")
	{
		AptAction a;
		a.kind = kind;
		a.name = name;
		return a;
	}

	struct FrameBuilder
	{
		std::vector<AptFrame> frames;
		std::vector<std::pair<std::string, Int>> labels;

		explicit FrameBuilder(size_t count) : frames(count) {}

		FrameBuilder &label(const char *name, Int frame)
		{
			labels.emplace_back(name, frame);
			return *this;
		}

		FrameBuilder &put(Int frame, const AptPlace &p)
		{
			AptFrame &f = frames[static_cast<size_t>(frame)];
			f.order.push_back(static_cast<Int>(f.places.size()));
			f.places.push_back(p);
			return *this;
		}

		FrameBuilder &act(Int frame, AptAction::Kind kind, const char *name = "")
		{
			frames[static_cast<size_t>(frame)].actions.push_back(action(kind, name));
			return *this;
		}

		AptTimeline build(const char *movie = "palantir")
		{
			AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
			timeline.setMovieName(movie);
			return timeline;
		}
	};

	struct SyntheticCommandRing
	{
		AptTimeline showHide;
		AptTimeline glass;
		AptTimeline toggleFlash;
		AptTimeline flashContainer;
		AptTimeline autoContainer;
		AptTimeline rot;
		AptTimeline traySlot;
		AptTimeline trays;
		AptTimeline subMenu;
		AptTimeline commandButtons;
		AptTimeline commandUi;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticCommandRing()
		{
			FrameBuilder sh(20);
			sh.label("_hide", 0).label("_show", 10);
			sh.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			showHide = sh.build();

			FrameBuilder gl(20);
			gl.label("_active", 0).label("_passive", 10);
			gl.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			glass = gl.build();

			FrameBuilder tf(15);
			tf.label("_open", 4);
			tf.act(0, AptAction::Kind::Stop).act(14, AptAction::Kind::Stop);
			toggleFlash = tf.build();

			FrameBuilder fc(1);
			for (Int i = 0; i < 6; ++i)
				fc.put(0, place(i + 1, 10, std::to_string(i).c_str()));
			flashContainer = fc.build();

			FrameBuilder ac(1);
			for (Int i = 0; i < 6; ++i)
				ac.put(0, place(i + 1, 10, std::to_string(i).c_str()));
			autoContainer = ac.build();

			FrameBuilder rt(1);
			rt.put(0, place(1, 100, "bttnFrame"));
			rot = rt.build();

			FrameBuilder ts(26);
			ts.label("_open", 0).label("_close", 16);
			ts.put(0, place(1, 40, "rot")).put(0, place(2, 10, "flashEffect"));
			ts.act(5, AptAction::Kind::Scripted)
				.act(15, AptAction::Kind::Stop)
				.act(16, AptAction::Kind::Scripted)
				.act(25, AptAction::Kind::Stop);
			traySlot = ts.build();

			FrameBuilder tr(30);
			tr.label("_1", 0).label("_2", 9).label("_3", 19);
			tr.put(0, place(1, 41, "0"))
				.put(9, place(2, 41, "1"))
				.put(19, place(3, 41, "2"));
			tr.act(0, AptAction::Kind::Stop).act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			trays = tr.build();

			FrameBuilder sm(29);
			sm.label("_hide", 0).label("_show", 9).label("_fadeOut", 19);
			sm.put(9, place(1, 42, "trays"));
			sm.act(8, AptAction::Kind::Stop)
				.act(9, AptAction::Kind::Scripted)
				.act(18, AptAction::Kind::Stop)
				.act(28, AptAction::Kind::Scripted);
			subMenu = sm.build();

			FrameBuilder cb(19);
			cb.label("_hide", 0).label("_show", 9);
			cb.put(9, place(1, 43, "subMenu0"))
				.put(9, place(2, 43, "subMenu1"))
				.put(9, place(3, 43, "subMenu2"))
				.put(9, place(4, 43, "subMenu3"));
			for (Int i = 0; i < 6; ++i)
				cb.put(9, place(20 + i, 11, ("glass" + std::to_string(i)).c_str()));
			for (Int i = 0; i < 4; ++i)
				cb.put(9, place(30 + i, 12, ("toggleFlash" + std::to_string(i)).c_str()));
			cb.put(9, place(40, 13, "FlashEffects"));
			cb.act(8, AptAction::Kind::Stop).act(18, AptAction::Kind::Stop);
			commandButtons = cb.build();

			FrameBuilder cui(19);
			cui.label("_hide", 0).label("_show", 9);
			cui.put(9, place(1, 10, "CostModifierUpgradeUI"))
				.put(9, place(2, 10, "RankUI"));
			cui.act(8, AptAction::Kind::Stop).act(18, AptAction::Kind::Stop);
			commandUi = cui.build();

			FrameBuilder r(1);
			r.put(0, place(1, 10, "CommandBackground"))
				.put(0, place(2, 51, "CommandUI"))
				.put(0, place(3, 50, "CommandButtons"))
				.put(0, place(4, 14, "AutoAbilityOverlays"));
			r.act(0, AptAction::Kind::Stop);
			root = r.build();

			table[10] = &showHide;
			table[11] = &glass;
			table[12] = &toggleFlash;
			table[13] = &flashContainer;
			table[14] = &autoContainer;
			table[40] = &rot;
			table[41] = &traySlot;
			table[42] = &trays;
			table[43] = &subMenu;
			table[50] = &commandButtons;
			table[51] = &commandUi;
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int ch) -> const AptTimeline * {
				const auto found = table.find(ch);
				return found == table.end() ? nullptr : found->second;
			});
		}
	};

	void loadUiMotionIni()
	{
		const char *path = std::getenv("GENERALSX_UIMOTION_INI");
		ASSERT_NE(path, nullptr);
		std::ifstream file(path);
		ASSERT_TRUE(file.good());
		std::ostringstream text;
		text << file.rdbuf();
		UiMotion::instance().clear();
		std::string error;
		ASSERT_TRUE(UiMotion::instance().parse(text.str(), error)) << error;
	}
}

TEST(RetailHudMotionCommandRing, OpenAndCloseRing)
{
	loadUiMotionIni();
	SyntheticCommandRing synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailCommandRingMotion motion;
	motion.attach(player);

	motion.setOpen(player, true);
	EXPECT_TRUE(motion.isOpen());
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandBackground"), 19);
	EXPECT_EQ(player.frameOf("CommandButtons"), 18);
	EXPECT_EQ(player.frameOf("CommandUI"), 18);

	motion.setOpen(player, false);
	EXPECT_FALSE(motion.isOpen());
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandBackground"), 9);
	EXPECT_EQ(player.frameOf("CommandButtons"), 8);
	EXPECT_EQ(player.frameOf("CommandUI"), 8);
}

TEST(RetailHudMotionCommandRing, ButtonHoverPressDisabledAndOverlays)
{
	loadUiMotionIni();
	SyntheticCommandRing synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailCommandRingMotion motion;
	motion.attach(player);

	motion.setOpen(player, true);
	player.advance(33);

	motion.setButtonVisible(player, 0, true);
	motion.setButtonEnabled(player, 0, true);
	motion.setButtonHovered(player, 0, true);
	EXPECT_TRUE(motion.buttonHovered(0));
	EXPECT_FALSE(motion.buttonPressed(0));

	motion.setButtonPressed(player, 0, true);
	EXPECT_TRUE(motion.buttonPressed(0));

	motion.setButtonEnabled(player, 0, false);
	EXPECT_FALSE(motion.buttonEnabled(0));
	EXPECT_FALSE(motion.buttonPressed(0));
	EXPECT_TRUE(motion.buttonHovered(0));

	motion.setButtonPressed(player, 0, true);
	EXPECT_FALSE(motion.buttonPressed(0));

	motion.setButtonEnabled(player, 0, true);
	EXPECT_TRUE(motion.buttonEnabled(0));
	EXPECT_TRUE(motion.buttonHovered(0));

	motion.setButtonPassive(player, 0, true);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/glass0"), 19);

	motion.setButtonPassive(player, 0, false);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/glass0"), 9);

	motion.setAutoAbility(player, 1, true);
	motion.setFlash(player, 2, true);
	motion.triggerToggleFlash(player, 0);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("AutoAbilityOverlays/1"), 19);
	EXPECT_EQ(player.frameOf("CommandButtons/FlashEffects/2"), 19);
	EXPECT_EQ(player.frameOf("CommandButtons/toggleFlash0"), 14);

	motion.setOpen(player, false);
	EXPECT_FALSE(motion.buttonHovered(0));
	EXPECT_FALSE(motion.buttonPressed(0));
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("AutoAbilityOverlays/1"), 9);
}

TEST(RetailHudMotionCommandRing, TrayOpenCountAlphaRampAndClose)
{
	loadUiMotionIni();
	SyntheticCommandRing synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailCommandRingMotion motion;
	motion.attach(player);

	motion.setOpen(player, true);
	player.advance(33);

	motion.openTray(player, 0, 2);
	EXPECT_EQ(motion.openTrayAnchor(), 0);
	EXPECT_EQ(motion.openTrayCount(), 2);

	for (int i = 0; i < 20; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0"), 18);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays"), 9);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays/0"), 15);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays/1"), 15);
	EXPECT_FLOAT_EQ(player.alphaRamp("CommandButtons/subMenu0/trays/0/rot").value_or(-1.0f), 100.0f);

	bool foundBttn = false;
	for (const AptResolved &p : player.displayList())
	{
		if (p.instancePath == "CommandButtons/subMenu0/trays/0/rot/bttnFrame")
		{
			foundBttn = true;
			EXPECT_FLOAT_EQ(p.mul[3], 1.0f);
		}
	}
	EXPECT_TRUE(foundBttn);

	motion.closeTray(player);
	EXPECT_EQ(motion.openTrayAnchor(), -1);
	EXPECT_EQ(motion.openTrayCount(), 0);
	for (int i = 0; i < 20; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0"), 8);
}

TEST(RetailHudMotionCommandRing, SwitchTrayClosesPreviousAndUpdatesCount)
{
	loadUiMotionIni();
	SyntheticCommandRing synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailCommandRingMotion motion;
	motion.attach(player);

	motion.setOpen(player, true);
	player.advance(33);

	motion.openTray(player, 0, 2);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays"), 9);

	motion.openTray(player, 2, 3);
	EXPECT_EQ(motion.openTrayAnchor(), 2);
	EXPECT_EQ(motion.openTrayCount(), 3);
	for (int i = 0; i < 20; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0"), 8);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu2"), 18);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu2/trays"), 19);
}

TEST(RetailHudMotionCommandRing, RequestsMadeBeforeTheFirstStepLandWhenPlaced)
{
	loadUiMotionIni();
	SyntheticCommandRing synth;
	AptPlayer player = synth.makePlayer();
	RetailCommandRingMotion motion;
	motion.attach(player);

	motion.setOpen(player, true);
	motion.setButtonPassive(player, 0, true);
	motion.openTray(player, 0, 2);
	for (int i = 0; i < 60; ++i)
		player.advance(33);

	EXPECT_EQ(player.requestedLabel("CommandButtons/glass0"), "_passive");
	EXPECT_EQ(player.frameOf("CommandButtons/glass0"), 19);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays"), 9);
	EXPECT_EQ(player.frameOf("CommandButtons/subMenu0/trays/1"), 15);
}
