#include "GameClient/RetailHeroBarMotion.h"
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

	AptAction action(AptAction::Kind kind, const char *label = "")
	{
		AptAction a;
		a.kind = kind;
		a.label = label;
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

		FrameBuilder &act(Int frame, AptAction::Kind kind, const char *labelName = "")
		{
			frames[static_cast<size_t>(frame)].actions.push_back(action(kind, labelName));
			return *this;
		}

		AptTimeline build(const char *movie)
		{
			AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
			timeline.setMovieName(movie);
			return timeline;
		}
	};

	void loadHeroMotionTable()
	{
		const char *path = std::getenv("GENERALSX_UIMOTION_INI");
		ASSERT_NE(path, nullptr);
		std::ifstream in(path);
		ASSERT_TRUE(in.good());
		std::ostringstream buffer;
		buffer << in.rdbuf();
		UiMotion::instance().clear();
		std::string error;
		ASSERT_TRUE(UiMotion::instance().parse(buffer.str(), error)) << error;
	}

	struct SyntheticHeroBar
	{
		AptTimeline selectLoop;
		AptTimeline selectedHighlight;
		AptTimeline attackedFlash;
		AptTimeline levelUpFlash;
		AptTimeline heroSlot;
		AptTimeline flashEffect;
		AptTimeline selectAllInner;
		AptTimeline selectAllImages;
		AptTimeline selectAllBttn;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticHeroBar()
		{
			FrameBuilder sl(55);
			sl.label("_loop", 14);
			sl.act(54, AptAction::Kind::GotoPlay, "_loop");
			selectLoop = sl.build("ingameheroselect");

			FrameBuilder sh(20);
			sh.label("_hide", 0).label("_show", 10);
			sh.put(10, place(1, 10, "HeroSelect"));
			sh.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			selectedHighlight = sh.build("ingameheroselect");

			FrameBuilder af(62);
			af.label("_stop", 0).label("_go", 10);
			af.act(0, AptAction::Kind::Scripted).act(9, AptAction::Kind::Stop)
				.act(10, AptAction::Kind::Play).act(29, AptAction::Kind::Scripted)
				.act(49, AptAction::Kind::Scripted).act(61, AptAction::Kind::GotoPlay, "_stop");
			attackedFlash = af.build("ingameheroselect");

			FrameBuilder lf(100);
			lf.label("_stop", 0).label("_go", 10);
			lf.act(9, AptAction::Kind::Stop).act(10, AptAction::Kind::Scripted)
				.act(99, AptAction::Kind::GotoPlay, "_stop");
			levelUpFlash = lf.build("ingameheroselect");

			FrameBuilder hs(37);
			hs.label("_unused", 0).label("_disabled", 7).label("_up", 15).label("_over", 22).label("_down", 30);
			hs.put(7, place(1, 90, "~Disabled"))
				.put(7, place(7, 11, "SelectedHighlight"))
				.put(7, place(9, 12, "AttackedFlash"))
				.put(7, place(11, 13, "LevelUpFlash"));
			hs.put(15, place(5, 91, "~Enabled"))
				.put(15, place(7, 11, "SelectedHighlight"))
				.put(15, place(9, 12, "AttackedFlash"))
				.put(15, place(11, 13, "LevelUpFlash"));
			hs.put(22, place(3, 92, "circleHighlight"))
				.put(22, place(5, 91, "~Enabled"))
				.put(22, place(7, 11, "SelectedHighlight"))
				.put(22, place(9, 12, "AttackedFlash"))
				.put(22, place(11, 13, "LevelUpFlash"));
			hs.put(30, place(5, 91, "~Enabled"))
				.put(30, place(7, 11, "SelectedHighlight"))
				.put(30, place(9, 12, "AttackedFlash"))
				.put(30, place(11, 13, "LevelUpFlash"));
			hs.act(6, AptAction::Kind::Stop).act(14, AptAction::Kind::Stop)
				.act(21, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop).act(36, AptAction::Kind::Stop);
			heroSlot = hs.build("ingameheroselect");

			FrameBuilder fe(20);
			fe.label("_hide", 0).label("_show", 10);
			fe.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			flashEffect = fe.build("ingameheroselect");

			FrameBuilder sai(40);
			sai.label("_unused", 0).label("_up", 10).label("_over", 20).label("_down", 30);
			sai.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop)
				.act(29, AptAction::Kind::Stop).act(39, AptAction::Kind::Stop);
			selectAllInner = sai.build("ingameheroselect");

			FrameBuilder sim(40);
			sim.label("_Men", 10).label("_Elves", 20).label("_Mordor", 30);
			sim.put(10, place(1, 20, "Images")).put(20, place(1, 20, "Images")).put(30, place(1, 20, "Images"));
			sim.act(10, AptAction::Kind::Scripted).act(19, AptAction::Kind::Stop)
				.act(20, AptAction::Kind::Scripted).act(29, AptAction::Kind::Stop)
				.act(30, AptAction::Kind::Scripted).act(39, AptAction::Kind::Stop);
			selectAllImages = sim.build("ingameheroselect");

			FrameBuilder sb(40);
			sb.label("_unused", 0).label("_up", 10).label("_over", 20).label("_down", 30);
			sb.put(0, place(3, 21, "Images"));
			sb.act(0, AptAction::Kind::Scripted).act(9, AptAction::Kind::Stop)
				.act(10, AptAction::Kind::Scripted).act(19, AptAction::Kind::Stop)
				.act(20, AptAction::Kind::Scripted).act(29, AptAction::Kind::Stop)
				.act(30, AptAction::Kind::Scripted).act(39, AptAction::Kind::Stop);
			selectAllBttn = sb.build("ingameheroselect");

			FrameBuilder r(29);
			r.label("_fadein", 9).label("_show", 19);
			r.put(0, place(1, 22, "SelectAllHeroesBttn"));
			for (Int i = 0; i < RetailHeroBarMotion::Slots; ++i)
			{
				r.put(0, place(10 + i, 14, ("Hero" + std::to_string(i + 1)).c_str(), static_cast<Real>(i * 75)));
				r.put(0, place(40 + i, 15, ("FlashEffect" + std::to_string(i + 1)).c_str(), static_cast<Real>(i * 75)));
			}
			r.act(9, AptAction::Kind::Play).act(28, AptAction::Kind::Stop);
			root = r.build("ingameheroselect");

			table = {
				{10, &selectLoop},
				{11, &selectedHighlight},
				{12, &attackedFlash},
				{13, &levelUpFlash},
				{14, &heroSlot},
				{15, &flashEffect},
				{20, &selectAllInner},
				{21, &selectAllImages},
				{22, &selectAllBttn},
			};
		}

		AptPlayer::Resolve resolver() const
		{
			return [this](Int character) -> const AptTimeline * {
				const auto found = table.find(character);
				return found == table.end() ? nullptr : found->second;
			};
		}
	};

	void step(AptPlayer &player, RetailHeroBarMotion &motion, Int ticks = 1)
	{
		for (Int i = 0; i < ticks; ++i)
		{
			player.advance(33);
			motion.syncChildren(player);
		}
	}
}

TEST(RetailHudMotionHeroBar, AliveSelectedHoverAndPress)
{
	loadHeroMotionTable();
	SyntheticHeroBar bar;
	AptPlayer player(bar.root, bar.resolver());
	player.placeAtRest("");
	RetailHeroBarMotion motion;
	motion.attach(player);
	motion.setVisible(player, true);
	step(player, motion, 25);

	RetailHeroSlotInput slot;
	slot.present = true;
	slot.alive = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Up);
	EXPECT_GE(player.frameOf("Hero1"), 15);
	EXPECT_LE(player.frameOf("Hero1"), 21);
	EXPECT_LT(player.frameOf("Hero1/SelectedHighlight"), 10);

	slot.selected = true;
	slot.hovered = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Over);
	EXPECT_GE(player.frameOf("Hero1"), 22);
	EXPECT_LE(player.frameOf("Hero1"), 29);
	EXPECT_GE(player.frameOf("Hero1/SelectedHighlight"), 10);

	slot.pressed = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Down);
	EXPECT_GE(player.frameOf("Hero1"), 30);

	slot.pressed = false;
	slot.hovered = false;
	slot.selected = false;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Up);
	EXPECT_GE(player.frameOf("Hero1"), 15);
	EXPECT_LE(player.frameOf("Hero1"), 21);
	EXPECT_LT(player.frameOf("Hero1/SelectedHighlight"), 10);
}

TEST(RetailHudMotionHeroBar, DeadAndRevivingOverridesHover)
{
	loadHeroMotionTable();
	SyntheticHeroBar bar;
	AptPlayer player(bar.root, bar.resolver());
	player.placeAtRest("");
	RetailHeroBarMotion motion;
	motion.attach(player);

	RetailHeroSlotInput slot;
	slot.present = true;
	slot.alive = false;
	slot.hovered = true;
	slot.selected = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Disabled);
	EXPECT_GE(player.frameOf("Hero1"), 7);
	EXPECT_LE(player.frameOf("Hero1"), 14);
	EXPECT_LT(player.frameOf("Hero1/SelectedHighlight"), 10);

	slot.alive = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_EQ(motion.slotState(0), RetailHeroSlotState::Over);
	EXPECT_GE(player.frameOf("Hero1"), 22);
	EXPECT_LE(player.frameOf("Hero1"), 29);
	EXPECT_GE(player.frameOf("Hero1/SelectedHighlight"), 10);
}

TEST(RetailHudMotionHeroBar, AttackedAndLevelUpFlashes)
{
	loadHeroMotionTable();
	SyntheticHeroBar bar;
	AptPlayer player(bar.root, bar.resolver());
	player.placeAtRest("");
	RetailHeroBarMotion motion;
	motion.attach(player);

	RetailHeroSlotInput slot;
	slot.present = true;
	slot.alive = true;
	slot.attacked = true;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 2);
	EXPECT_GE(player.frameOf("Hero1/AttackedFlash"), 10);
	EXPECT_TRUE(player.isPlaying("Hero1/AttackedFlash"));

	step(player, motion, 45);
	EXPECT_GE(player.frameOf("Hero1/AttackedFlash"), 10);
	EXPECT_TRUE(player.isPlaying("Hero1/AttackedFlash"));

	slot.attacked = false;
	motion.setHeroSlot(player, 0, slot);
	step(player, motion, 80);
	EXPECT_EQ(player.frameOf("Hero1/AttackedFlash"), 9);
	EXPECT_FALSE(player.isPlaying("Hero1/AttackedFlash"));

	motion.triggerLevelUp(player, 0);
	step(player, motion, 2);
	EXPECT_GE(player.frameOf("Hero1/LevelUpFlash"), 10);
	EXPECT_TRUE(player.isPlaying("Hero1/LevelUpFlash"));
	step(player, motion, 105);
	EXPECT_EQ(player.frameOf("Hero1/LevelUpFlash"), 9);
	EXPECT_FALSE(player.isPlaying("Hero1/LevelUpFlash"));
}

TEST(RetailHudMotionHeroBar, SelectAllFactionAndStates)
{
	loadHeroMotionTable();
	SyntheticHeroBar bar;
	AptPlayer player(bar.root, bar.resolver());
	player.placeAtRest("");
	RetailHeroBarMotion motion;
	motion.attach(player);

	motion.setFaction(player, "Elves");
	motion.setSelectAllState(player, true, false, false);
	step(player, motion, 3);
	EXPECT_EQ(motion.selectAllState(), RetailHeroSlotState::Up);
	EXPECT_GE(player.frameOf("SelectAllHeroesBttn"), 10);
	EXPECT_LE(player.frameOf("SelectAllHeroesBttn"), 19);
	EXPECT_GE(player.frameOf("SelectAllHeroesBttn/Images"), 20);
	EXPECT_LE(player.frameOf("SelectAllHeroesBttn/Images"), 29);
	EXPECT_GE(player.frameOf("SelectAllHeroesBttn/Images/Images"), 10);
	EXPECT_LE(player.frameOf("SelectAllHeroesBttn/Images/Images"), 19);

	motion.setSelectAllState(player, true, true, false);
	step(player, motion, 2);
	EXPECT_EQ(motion.selectAllState(), RetailHeroSlotState::Over);
	EXPECT_GE(player.frameOf("SelectAllHeroesBttn"), 20);
	EXPECT_LE(player.frameOf("SelectAllHeroesBttn"), 29);
	EXPECT_GE(player.frameOf("SelectAllHeroesBttn/Images/Images"), 20);
	EXPECT_LE(player.frameOf("SelectAllHeroesBttn/Images/Images"), 29);

	motion.setSelectAllState(player, false, false, false);
	step(player, motion, 2);
	EXPECT_EQ(motion.selectAllState(), RetailHeroSlotState::Unused);
	EXPECT_LT(player.frameOf("SelectAllHeroesBttn"), 10);
	EXPECT_LT(player.frameOf("SelectAllHeroesBttn/Images/Images"), 10);
}

TEST(RetailHudMotionHeroBar, SlotStateSetBeforeTheFirstStepLands)
{
	loadHeroMotionTable();
	SyntheticHeroBar bar;
	AptPlayer player(bar.root, bar.resolver());
	RetailHeroBarMotion motion;
	motion.attach(player);

	RetailHeroSlotInput slot;
	slot.present = true;
	slot.alive = true;
	slot.selected = true;
	motion.setVisible(player, true);
	motion.setHeroSlot(player, 0, slot);
	motion.setSelectAllState(player, true, false, false);
	step(player, motion, 40);

	EXPECT_EQ(player.frameOf("Hero1"), 21);
	EXPECT_EQ(player.frameOf("Hero1/SelectedHighlight"), 19);
	EXPECT_EQ(player.frameOf("SelectAllHeroesBttn"), 19);
}
