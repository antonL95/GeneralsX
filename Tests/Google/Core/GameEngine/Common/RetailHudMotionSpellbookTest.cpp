#include "GameClient/RetailSpellbookMotion.h"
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

		AptTimeline build(const char *movie)
		{
			AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
			timeline.setMovieName(movie);
			return timeline;
		}
	};

	struct SyntheticSideColumn
	{
		AptTimeline frame;
		AptTimeline glass;
		AptTimeline button;
		AptTimeline flash;
		AptTimeline flashContainer;
		AptTimeline buttonSet;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticSideColumn()
		{
			FrameBuilder fr(40);
			fr.label("_middle", 0).label("_top", 10).label("_topbottom", 20).label("_bottom", 30);
			fr.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop)
				.act(29, AptAction::Kind::Stop).act(39, AptAction::Kind::Stop);
			frame = fr.build("ingamesidecommandbar");

			FrameBuilder gl(20);
			gl.label("_active", 0).label("_passive", 10);
			gl.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			glass = gl.build("ingamesidecommandbar");

			FrameBuilder btn(21);
			btn.label("_hide", 0).label("_show", 10);
			btn.put(10, place(1, 10, "Frame")).put(10, place(2, 11, "ButtonGlass"));
			btn.act(9, AptAction::Kind::Stop).act(20, AptAction::Kind::Stop);
			button = btn.build("ingamesidecommandbar");

			FrameBuilder fl(20);
			fl.label("_hide", 0).label("_show", 10);
			fl.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			flash = fl.build("ingamesidecommandbar");

			FrameBuilder fc(1);
			for (Int i = 0; i < 12; ++i)
				fc.put(0, place(i + 1, 13, ("Button" + std::to_string(i)).c_str()));
			flashContainer = fc.build("ingamesidecommandbar");

			FrameBuilder bs(1);
			for (Int i = 0; i < 12; ++i)
				bs.put(0, place(i + 1, 12, ("Button" + std::to_string(i)).c_str()));
			bs.put(0, place(20, 14, "flashEffects"));
			buttonSet = bs.build("ingamesidecommandbar");

			FrameBuilder r(42);
			r.label("_hide", 1).label("_fadeIn", 11).label("_fadeOut", 31);
			r.put(0, place(1, 15, "ButtonSet"));
			r.act(10, AptAction::Kind::Stop).act(30, AptAction::Kind::Stop).act(41, AptAction::Kind::Stop);
			root = r.build("ingamesidecommandbar");

			table[10] = &frame;
			table[11] = &glass;
			table[12] = &button;
			table[13] = &flash;
			table[14] = &flashContainer;
			table[15] = &buttonSet;
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int ch) -> const AptTimeline * {
				const auto found = table.find(ch);
				return found == table.end() ? nullptr : found->second;
			});
		}
	};

	struct SyntheticSpellbookColumn
	{
		AptTimeline showHide;
		AptTimeline glass;
		AptTimeline highlight;
		AptTimeline spell;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticSpellbookColumn()
		{
			FrameBuilder sh(20);
			sh.label("_hide", 0).label("_show", 10);
			sh.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			showHide = sh.build("ingamespellbook");

			FrameBuilder gl(20);
			gl.label("_active", 0).label("_passive", 10);
			gl.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			glass = gl.build("ingamespellbook");

			FrameBuilder hl(45);
			hl.label("_stop", 0).label("_go", 10).label("_loop", 11);
			hl.act(0, AptAction::Kind::Stop)
				.act(10, AptAction::Kind::Scripted)
				.act(41, AptAction::Kind::Scripted);
			highlight = hl.build("ingamespellbook");

			FrameBuilder sp(68);
			sp.label("_unused", 0)
				.label("_disabled", 7)
				.label("_extraDisabled", 15)
				.label("_static", 23)
				.label("_notReady", 31)
				.label("_visuallyEnabled", 38)
				.label("_up", 46)
				.label("_over", 53)
				.label("_down", 61);
			sp.put(7, place(1, 11, "Glass"))
				.put(7, place(2, 10, "FlashEffect"))
				.put(7, place(3, 12, "HighlightOverlay"));
			sp.act(6, AptAction::Kind::Stop)
				.act(7, AptAction::Kind::Scripted).act(14, AptAction::Kind::Stop)
				.act(22, AptAction::Kind::Stop)
				.act(23, AptAction::Kind::Scripted).act(30, AptAction::Kind::Stop)
				.act(31, AptAction::Kind::Scripted).act(37, AptAction::Kind::Stop)
				.act(38, AptAction::Kind::Scripted).act(45, AptAction::Kind::Stop)
				.act(46, AptAction::Kind::Scripted).act(52, AptAction::Kind::Stop)
				.act(53, AptAction::Kind::Scripted).act(60, AptAction::Kind::Stop)
				.act(61, AptAction::Kind::Scripted).act(67, AptAction::Kind::Stop);
			spell = sp.build("ingamespellbook");

			FrameBuilder r(18);
			r.label("_hide", 0).label("_show", 9);
			for (Int i = 1; i <= 4; ++i)
			{
				r.put(9, place(i * 3, 10, ("Spell" + std::to_string(i) + "Frame").c_str()));
				r.put(9, place(i * 3 + 1, 13, ("Spell" + std::to_string(i)).c_str()));
				r.put(9, place(i * 3 + 2, 12, ("Spell" + std::to_string(i) + "Highlight").c_str()));
			}
			r.act(8, AptAction::Kind::Stop).act(17, AptAction::Kind::Stop);
			root = r.build("ingamespellbook");

			table[10] = &showHide;
			table[11] = &glass;
			table[12] = &highlight;
			table[13] = &spell;
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int ch) -> const AptTimeline * {
				const auto found = table.find(ch);
				return found == table.end() ? nullptr : found->second;
			});
		}
	};

	struct SyntheticSpellStore
	{
		AptTimeline title;
		AptTimeline helpText;
		AptTimeline actionButton;
		AptTimeline buttonsMain;
		AptTimeline spellNode;
		AptTimeline buttons;
		AptTimeline store;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticSpellStore()
		{
			FrameBuilder t(25);
			t.label("_open", 0).label("_opened", 15).label("_close", 16);
			t.act(15, AptAction::Kind::Stop).act(24, AptAction::Kind::Stop);
			title = t.build("spellstore");

			FrameBuilder ht(20);
			ht.label("_off", 0).label("_on", 10);
			ht.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			helpText = ht.build("spellstore");

			FrameBuilder ab(70);
			ab.label("_reveal", 0)
				.label("_up", 10)
				.label("_over", 20)
				.label("_rollout", 30)
				.label("_down", 40)
				.label("_enable", 50)
				.label("_disabled", 60)
				.label("_exit", 65);
			ab.act(9, AptAction::Kind::Stop)
				.act(19, AptAction::Kind::Stop)
				.act(29, AptAction::Kind::Stop)
				.act(39, AptAction::Kind::Stop)
				.act(49, AptAction::Kind::Stop)
				.act(56, AptAction::Kind::Scripted)
				.act(64, AptAction::Kind::Stop)
				.act(69, AptAction::Kind::Stop);
			actionButton = ab.build("spellstore");

			FrameBuilder bm(10);
			bm.label("_open", 0);
			bm.put(0, place(1, 20, "Accept")).put(0, place(2, 20, "Reset"));
			bm.act(9, AptAction::Kind::Stop);
			buttonsMain = bm.build("spellstore");

			FrameBuilder sn(185);
			sn.label("_unused", 0)
				.label("_fade_in", 10)
				.label("_disabled", 20)
				.label("_disabled_level", 36)
				.label("_already_purchased", 48)
				.label("_purchased", 96)
				.label("_active", 116)
				.label("_active_stopped", 158)
				.label("_active_over", 160)
				.label("_active_out", 172);
			sn.act(9, AptAction::Kind::Stop)
				.act(19, AptAction::Kind::Scripted)
				.act(35, AptAction::Kind::Stop)
				.act(47, AptAction::Kind::Stop)
				.act(95, AptAction::Kind::Stop)
				.act(115, AptAction::Kind::Stop)
				.act(158, AptAction::Kind::Stop)
				.act(171, AptAction::Kind::Stop)
				.act(184, AptAction::Kind::Stop);
			spellNode = sn.build("spellstore");

			FrameBuilder b(35);
			b.label("_hide", 0).label("_show", 10);
			b.put(0, place(1, 21, "ButtonsMain"));
			for (Int i = 1; i <= 16; ++i)
				b.put(0, place(10 + i, 22, ("Spell" + std::to_string(i)).c_str()));
			b.act(9, AptAction::Kind::Stop)
				.act(10, AptAction::Kind::Scripted)
				.act(14, AptAction::Kind::Scripted)
				.act(18, AptAction::Kind::Scripted)
				.act(22, AptAction::Kind::Scripted)
				.act(34, AptAction::Kind::Stop);
			buttons = b.build("spellstore");

			FrameBuilder s(40);
			s.label("_campaignGood", 0).label("_campaignEvil", 14).label("_multiplayer", 29);
			s.put(0, place(1, 19, "SpellHelpText")).put(0, place(2, 23, "Buttons"));
			s.act(13, AptAction::Kind::Stop).act(28, AptAction::Kind::Stop).act(39, AptAction::Kind::Stop);
			store = s.build("spellstore");

			FrameBuilder r(24);
			r.label("_open", 0).label("_close", 17);
			r.put(0, place(1, 18, "Title")).put(0, place(2, 24, "SpellStore"));
			r.act(10, AptAction::Kind::Scripted)
				.act(16, AptAction::Kind::Stop)
				.act(23, AptAction::Kind::Stop);
			root = r.build("spellstore");

			table[18] = &title;
			table[19] = &helpText;
			table[20] = &actionButton;
			table[21] = &buttonsMain;
			table[22] = &spellNode;
			table[23] = &buttons;
			table[24] = &store;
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

TEST(RetailHudMotionSpellbook, SideColumnOpenNeighbourFramesAndClose)
{
	loadUiMotionIni();
	SyntheticSideColumn synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailSideColumnMotion motion;

	motion.setOpen(player, true);
	EXPECT_TRUE(motion.isOpen());
	motion.setButtonState(player, 0, true, false);
	motion.setButtonState(player, 1, true, true);
	motion.setButtonState(player, 2, true, false);
	motion.setButtonState(player, 3, false, false);
	motion.syncFrames(player);

	for (int i = 0; i < 25; ++i)
	{
		player.advance(33);
		motion.syncFrames(player);
	}

	EXPECT_EQ(player.frameOf(""), 30);
	EXPECT_EQ(player.frameOf("ButtonSet/Button0"), 20);
	EXPECT_EQ(player.frameOf("ButtonSet/Button0/Frame"), 19);
	EXPECT_EQ(player.frameOf("ButtonSet/Button1/Frame"), 9);
	EXPECT_EQ(player.frameOf("ButtonSet/Button1/ButtonGlass"), 19);
	EXPECT_EQ(player.frameOf("ButtonSet/Button2/Frame"), 39);
	EXPECT_EQ(player.frameOf("ButtonSet/Button3"), 9);

	motion.setButtonState(player, 1, false, false);
	motion.setButtonState(player, 2, false, false);
	motion.syncFrames(player);
	for (int i = 0; i < 15; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("ButtonSet/Button0/Frame"), 29);

	motion.setOpen(player, false);
	EXPECT_FALSE(motion.isOpen());
	for (int i = 0; i < 15; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf(""), 41);
}

TEST(RetailHudMotionSpellbook, SpellColumnStatesHoverPressAndCooldown)
{
	loadUiMotionIni();
	SyntheticSpellbookColumn synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailSpellbookColumnMotion motion;
	motion.attach(player);

	motion.setVisibleCount(player, 2);
	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Up);
	motion.setSpellState(player, 1, RetailSpellColumnSlotState::NotReady);
	for (int i = 0; i < 15; ++i)
		player.advance(33);

	EXPECT_EQ(player.frameOf(""), 17);
	EXPECT_EQ(player.frameOf("Spell1Frame"), 19);
	EXPECT_EQ(player.frameOf("Spell2Frame"), 19);
	EXPECT_EQ(player.frameOf("Spell3Frame"), 9);
	EXPECT_EQ(player.frameOf("Spell1"), 52);
	EXPECT_EQ(player.frameOf("Spell2"), 37);
	EXPECT_EQ(player.frameOf("Spell1/Glass"), 9);

	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Over);
	for (int i = 0; i < 10; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("Spell1"), 60);

	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Down);
	for (int i = 0; i < 10; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("Spell1"), 67);

	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Static);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("Spell1/Glass"), 19);

	motion.setVisibleCount(player, 0);
	for (int i = 0; i < 12; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf(""), 8);
}

TEST(RetailHudMotionSpellbook, SpellStoreOpenHoverPurchaseUnaffordableAndClose)
{
	loadUiMotionIni();
	SyntheticSpellStore synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailSpellStoreMotion motion;
	motion.attach(player);

	motion.setSlotState(player, 0, RetailSpellStoreSlotState::Available);
	motion.setSlotState(player, 1, RetailSpellStoreSlotState::Unaffordable);
	motion.setSlotState(player, 2, RetailSpellStoreSlotState::AlreadyPurchased);
	motion.setSlotState(player, 3, RetailSpellStoreSlotState::Unused);

	motion.open(player, RetailSpellStoreMode::Multiplayer);
	EXPECT_TRUE(motion.isOpen());
	EXPECT_FALSE(motion.isClosing());

	for (int i = 0; i < 75; ++i)
		player.advance(33);

	EXPECT_EQ(player.frameOf(""), 16);
	EXPECT_EQ(player.frameOf("Title"), 15);
	EXPECT_EQ(player.frameOf("SpellStore"), 39);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons"), 34);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell1"), 158);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell2"), 35);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell3"), 95);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell4"), 9);

	motion.setSlotHovered(player, 0, true);
	motion.setHelpVisible(player, true);
	for (int i = 0; i < 15; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell1"), 171);
	EXPECT_EQ(player.frameOf("SpellStore/SpellHelpText"), 19);

	motion.setSlotHovered(player, 0, false);
	motion.setHelpVisible(player, false);
	for (int i = 0; i < 15; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell1"), 184);
	EXPECT_EQ(player.frameOf("SpellStore/SpellHelpText"), 9);

	motion.setSlotHovered(player, 1, true);
	for (int i = 0; i < 10; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell2"), 35);

	motion.setSlotState(player, 0, RetailSpellStoreSlotState::Purchased);
	motion.setActionsEnabled(player, true);
	motion.setActionHovered(player, RetailSpellStoreAction::Accept, true);
	for (int i = 0; i < 25; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/Spell1"), 115);
	EXPECT_EQ(player.frameOf("SpellStore/Buttons/ButtonsMain/Accept"), 29);

	motion.close(player);
	EXPECT_TRUE(motion.isClosing());
	for (int i = 0; i < 12; ++i)
	{
		player.advance(33);
		motion.update(player);
	}
	EXPECT_EQ(player.frameOf(""), 23);
	EXPECT_EQ(player.frameOf("Title"), 24);
	EXPECT_FALSE(motion.isOpen());
	EXPECT_FALSE(motion.isClosing());
}

TEST(RetailHudMotionSpellbook, SpellColumnStatesSetInOneTickBeforePlacementAllLand)
{
	loadUiMotionIni();
	SyntheticSpellbookColumn synth;
	AptPlayer player = synth.makePlayer();
	RetailSpellbookColumnMotion motion;
	motion.attach(player);

	motion.setVisibleCount(player, 4);
	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Up);
	motion.setSpellState(player, 1, RetailSpellColumnSlotState::Disabled);
	motion.setSpellState(player, 2, RetailSpellColumnSlotState::Static);
	motion.setSpellState(player, 3, RetailSpellColumnSlotState::NotReady);
	for (int i = 0; i < 40; ++i)
		player.advance(33);

	EXPECT_EQ(player.frameOf("Spell1"), 52);
	EXPECT_EQ(player.frameOf("Spell2"), 14);
	EXPECT_EQ(player.frameOf("Spell3"), 30);
	EXPECT_EQ(player.frameOf("Spell4"), 37);
}

TEST(RetailHudMotionSpellbook, SideColumnGlassSetBeforeTheFirstStepLands)
{
	loadUiMotionIni();
	SyntheticSideColumn synth;
	AptPlayer player = synth.makePlayer();
	RetailSideColumnMotion motion;

	motion.setOpen(player, true);
	motion.setButtonState(player, 1, true, true);
	for (int i = 0; i < 40; ++i)
	{
		player.advance(33);
		motion.syncFrames(player);
	}

	EXPECT_EQ(player.frameOf(""), 30);
	EXPECT_EQ(player.frameOf("ButtonSet/Button1"), 20);
	EXPECT_EQ(player.frameOf("ButtonSet/Button1/ButtonGlass"), 19);
}

TEST(RetailHudMotionSpellbook, SpellStoreNeverDrawsTheAuthoringBackground)
{
	EXPECT_FALSE(RetailSpellStoreMotion::drawsPlacement("SpellStoreBackground"));
	EXPECT_FALSE(RetailSpellStoreMotion::drawsPlacement("SpellStoreBackground/@1"));
	EXPECT_TRUE(RetailSpellStoreMotion::drawsPlacement("SpellStore/@1"));
	EXPECT_TRUE(RetailSpellStoreMotion::drawsPlacement("Title/Title_Text"));
}

TEST(RetailHudMotionSpellbook, StaticSpellSlotShowsPassiveGlassAndIgnoresHover)
{
	loadUiMotionIni();
	SyntheticSpellbookColumn synth;
	AptPlayer player = synth.makePlayer();
	player.placeAtRest("");
	RetailSpellbookColumnMotion motion;
	motion.attach(player);

	motion.setVisibleCount(player, 2);
	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Static);
	motion.setSpellState(player, 1, RetailSpellColumnSlotState::Up);
	for (int i = 0; i < 20; ++i)
		player.advance(33);

	EXPECT_EQ(player.frameOf("Spell1"), 30);
	EXPECT_EQ(player.frameOf("Spell1/Glass"), 19);
	EXPECT_EQ(player.frameOf("Spell2"), 52);
	EXPECT_EQ(player.frameOf("Spell2/Glass"), 9);

	motion.setSpellState(player, 0, RetailSpellColumnSlotState::Static);
	for (int i = 0; i < 10; ++i)
		player.advance(33);
	EXPECT_EQ(player.frameOf("Spell1"), 30);
	EXPECT_EQ(player.frameOf("Spell1/Glass"), 19);
}
