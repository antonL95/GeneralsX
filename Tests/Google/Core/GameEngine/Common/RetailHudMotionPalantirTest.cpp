#include "GameClient/RetailPalantirMotion.h"
#include "GameClient/UiClock.h"
#include "GameClient/UiMotion.h"

#include <gtest/gtest.h>

#include <chrono>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <thread>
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

	struct SyntheticPalantir
	{
		AptTimeline highlight;
		AptTimeline progressBar;
		AptTimeline magicClip;
		AptTimeline magic;
		AptTimeline objectivesClip;
		AptTimeline objectives;
		AptTimeline buttons;
		AptTimeline palantirButtons;
		AptTimeline back;
		AptTimeline frame;
		AptTimeline highlightGlass;
		AptTimeline cpFlash;
		AptTimeline messenger;
		AptTimeline root;
		std::map<Int, const AptTimeline *> table;

		SyntheticPalantir()
		{
			FrameBuilder hl(12);
			hl.label("_hide", 0).label("_show", 6).act(5, AptAction::Kind::Stop).act(11, AptAction::Kind::Stop);
			highlight = hl.build();

			FrameBuilder pbBar(101);
			AptPlace maskPlace = place(1, 90, "", 0);
			maskPlace.flags |= 64u;
			maskPlace.clipDepth = 2;
			pbBar.put(0, maskPlace).put(0, place(2, 91, "", 0));
			progressBar = pbBar.build();

			FrameBuilder mc(40);
			mc.label("_disabled", 0).label("_up", 10).label("_over", 20).label("_down", 30);
			mc.put(0, place(1, 20, "HighlightOverlay", 0));
			mc.act(9, AptAction::Kind::Stop)
				.act(10, AptAction::Kind::Scripted)
				.act(19, AptAction::Kind::Stop)
				.act(20, AptAction::Kind::Scripted)
				.act(29, AptAction::Kind::Stop)
				.act(39, AptAction::Kind::Stop);
			magicClip = mc.build();

			FrameBuilder pm(20);
			pm.label("_blank", 0).label("_evenstar", 6).label("_ring", 12);
			pm.put(0, place(1, 32, "ProgressBar", 0))
				.put(0, place(2, 21, "ButtonClip", 0))
				.put(0, place(3, 30, "LevelUpBackground", 0))
				.put(0, place(4, 30, "LevelUpForeground", 0));
			pm.act(0, AptAction::Kind::Stop).act(6, AptAction::Kind::Stop).act(12, AptAction::Kind::Stop);
			magic = pm.build();

			FrameBuilder oc(30);
			oc.label("_up", 0).label("_over", 10).label("_down", 20);
			oc.put(0, place(1, 20, "Highlight", 0));
			oc.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop);
			objectivesClip = oc.build();

			FrameBuilder obj(20);
			obj.label("_evenstar", 0).label("_ring", 10);
			obj.put(0, place(1, 23, "ButtonClip", 0));
			obj.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			objectives = obj.build();

			FrameBuilder btns(30);
			btns.label("_hide", 0).label("_single", 10).label("_double", 20);
			btns.put(10, place(4, 22, "PlayerMagic", 0))
				.put(10, place(37, 24, "Objectives", 0))
				.put(10, place(38, 20, "playerMagicFlashEffect", 0))
				.put(10, place(39, 20, "objectivesFlashEffect", 0));
			btns.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop);
			buttons = btns.build();

			FrameBuilder pb(20);
			pb.label("_show", 0).label("_hide", 10);
			pb.put(0, place(1, 25, "Buttons", 0));
			pb.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop);
			palantirButtons = pb.build();

			FrameBuilder bk(50);
			bk.label("_hide", 0).label("_goodSingle", 10).label("_good", 20).label("_evilSingle", 30).label("_evil", 40);
			bk.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop)
				.act(39, AptAction::Kind::Stop).act(49, AptAction::Kind::Stop);
			back = bk.build();

			frame = bk.build();

			FrameBuilder sg(30);
			sg.label("_hide", 0).label("_single", 10).label("_double", 20);
			sg.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop);
			highlightGlass = sg.build();

			FrameBuilder cf(20);
			cf.label("_stop", 0).label("_go", 8);
			cf.act(0, AptAction::Kind::Stop).act(8, AptAction::Kind::Sound, "Gui_PalantirResourceBarFlash").act(19, AptAction::Kind::Stop);
			cpFlash = cf.build();

			FrameBuilder msg(45);
			msg.label("_unused", 0).label("_up", 10).label("_over", 20).label("_rollOut", 30).label("_down", 37);
			msg.act(9, AptAction::Kind::Stop).act(19, AptAction::Kind::Stop).act(29, AptAction::Kind::Stop)
				.act(36, AptAction::Kind::Stop).act(44, AptAction::Kind::Stop);
			messenger = msg.build();

			FrameBuilder rt(1);
			rt.put(0, place(1, 27, "PalantirBack"))
				.put(0, place(2, 28, "PalantirFrame"))
				.put(0, place(3, 29, "PalantirSpectralHighlight"))
				.put(0, place(4, 26, "PalantirButtons"))
				.put(0, place(5, 30, "CommandPointsFlash"))
				.put(0, place(6, 31, "messengerButton"));
			root = rt.build();

			table = {
				{20, &highlight},
				{21, &magicClip},
				{22, &magic},
				{23, &objectivesClip},
				{24, &objectives},
				{25, &buttons},
				{26, &palantirButtons},
				{27, &back},
				{28, &frame},
				{29, &highlightGlass},
				{30, &cpFlash},
				{31, &messenger},
				{32, &progressBar},
			};
		}

		std::unique_ptr<AptPlayer> createPlayer() const
		{
			auto resolve = [this](Int character) -> const AptTimeline * {
				const auto found = table.find(character);
				return found == table.end() ? nullptr : found->second;
			};
			auto player = std::make_unique<AptPlayer>(root, resolve);
			player->placeAtRest("");
			return player;
		}
	};

	class RetailHudMotionPalantirTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			UiMotion::instance().clear();
			const char *iniPath = std::getenv("GENERALSX_UIMOTION_INI");
			ASSERT_NE(iniPath, nullptr);
			std::ifstream in(iniPath);
			ASSERT_TRUE(in.good());
			std::ostringstream text;
			text << in.rdbuf();
			std::string error;
			ASSERT_TRUE(UiMotion::instance().parse(text.str(), error)) << error;
		}

		void TearDown() override
		{
			UiMotion::instance().clear();
			UiClock::instance().setMode(UiClock::Mode::Real);
		}
	};
}

TEST_F(RetailHudMotionPalantirTest, DisabledWhileHovered)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	player->advance(33 * 2);

	motion.setRimHovered(*player, RetailPalantirRim::PlayerMagic, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip"), 29);

	motion.setRimEnabled(*player, RetailPalantirRim::PlayerMagic, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip"), 9);

	motion.setRimHovered(*player, RetailPalantirRim::PlayerMagic, false);
	motion.setRimHovered(*player, RetailPalantirRim::PlayerMagic, true);
	player->advance(33 * 4);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip"), 9);

	motion.setRimEnabled(*player, RetailPalantirRim::PlayerMagic, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip"), 29);
}

TEST_F(RetailHudMotionPalantirTest, HoverAnimatesWhilePaused)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	player->advance(33 * 2);

	motion.setRimHovered(*player, RetailPalantirRim::Objectives, true);
	const Int startFrame = player->frameOf("PalantirButtons/Buttons/Objectives/ButtonClip");

	UiClock clock;
	clock.setMode(UiClock::Mode::Real);
	clock.tick();
	const bool gamePaused = true;
	for (int i = 0; i < 4 && gamePaused; ++i)
	{
		std::this_thread::sleep_for(std::chrono::milliseconds(40));
		clock.tick();
		motion.advance(*player, clock.elapsedSinceLastTick());
	}

	const Int endFrame = player->frameOf("PalantirButtons/Buttons/Objectives/ButtonClip");
	EXPECT_GT(endFrame, startFrame);
	EXPECT_GE(endFrame, 12);
}

TEST_F(RetailHudMotionPalantirTest, ThemeSelectsFactionAndGlobeMode)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);

	motion.setTheme(*player, true, false, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirBack"), 39);
	EXPECT_EQ(player->frameOf("PalantirFrame"), 39);
	EXPECT_EQ(player->frameOf("PalantirSpectralHighlight"), 19);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons"), 19);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic"), 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives"), 19);

	motion.setTheme(*player, false, true, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirBack"), 29);
	EXPECT_EQ(player->frameOf("PalantirFrame"), 29);
	EXPECT_EQ(player->frameOf("PalantirSpectralHighlight"), 29);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons"), 29);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic"), 0);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives"), 9);
}

TEST_F(RetailHudMotionPalantirTest, PressReleaseLeaveAndFlashSound)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	player->advance(33 * 2);

	motion.setRimHovered(*player, RetailPalantirRim::Objectives, true);
	player->advance(33 * 2);
	motion.setRimPressed(*player, RetailPalantirRim::Objectives, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives/ButtonClip"), 29);

	motion.setRimPressed(*player, RetailPalantirRim::Objectives, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives/ButtonClip"), 19);

	motion.setRimHovered(*player, RetailPalantirRim::Objectives, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives/ButtonClip"), 9);

	motion.triggerCommandPointsFlash(*player);
	const std::vector<AptAction> events = motion.advance(*player, 33 * 2);
	ASSERT_EQ(events.size(), 1u);
	EXPECT_EQ(events[0].kind, AptAction::Kind::Sound);
	EXPECT_EQ(events[0].name, "Gui_PalantirResourceBarFlash");
}

TEST_F(RetailHudMotionPalantirTest, HighlightedPlayerMagicDrivesHighlightOverlay)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	motion.setRimHighlighted(*player, RetailPalantirRim::PlayerMagic, true);
	motion.setRimHovered(*player, RetailPalantirRim::PlayerMagic, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip/HighlightOverlay"), 11);

	motion.setRimHighlighted(*player, RetailPalantirRim::PlayerMagic, false);
	motion.setRimHovered(*player, RetailPalantirRim::PlayerMagic, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ButtonClip/HighlightOverlay"), 5);
}

TEST_F(RetailHudMotionPalantirTest, PowerProgressAndClipMaskMetadata)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	motion.setPowerProgress(*player, 0.0f);
	player->advance(33 * 4);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ProgressBar"), 0);
	EXPECT_FALSE(player->isPlaying("PalantirButtons/Buttons/PlayerMagic/ProgressBar"));

	motion.setPowerProgress(*player, 0.5f);
	player->advance(33 * 4);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ProgressBar"), 50);

	motion.setPowerProgress(*player, 1.0f);
	player->advance(33 * 4);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/ProgressBar"), 100);

	const std::vector<AptResolved> list = player->displayList("PalantirButtons/Buttons/PlayerMagic/ProgressBar");
	ASSERT_EQ(list.size(), 2u);
	EXPECT_EQ(list[0].clipDepth, 2);
	EXPECT_TRUE(list[0].isMask);
	EXPECT_EQ(list[1].clipDepth, 0);
	EXPECT_FALSE(list[1].isMask);
}

TEST_F(RetailHudMotionPalantirTest, PowerFlashAndLevelUpStayIdleUntilTriggered)
{
	SyntheticPalantir fixture;
	auto player = fixture.createPlayer();
	RetailPalantirMotion motion;
	motion.attach(*player);
	motion.setTheme(*player, false, true, true);
	motion.setRimHighlighted(*player, RetailPalantirRim::PlayerMagic, true);
	motion.setPowerPointsFlash(*player, false);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/playerMagicFlashEffect"), 0);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/LevelUpBackground"), 0);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/LevelUpForeground"), 0);

	motion.triggerPowerLevelUp(*player);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/LevelUpBackground"), 19);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic/LevelUpForeground"), 19);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/playerMagicFlashEffect"), 0);

	motion.setPowerPointsFlash(*player, true);
	player->advance(33 * 12);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/playerMagicFlashEffect"), 11);
}

TEST_F(RetailHudMotionPalantirTest, ThemeSetBeforeTheFirstStepLands)
{
	SyntheticPalantir fixture;
	auto player = std::make_unique<AptPlayer>(fixture.root, [&fixture](Int character) -> const AptTimeline * {
		const auto found = fixture.table.find(character);
		return found == fixture.table.end() ? nullptr : found->second;
	});
	RetailPalantirMotion motion;
	motion.attach(*player);

	motion.setTheme(*player, false, true, true);
	player->advance(33 * 40);

	EXPECT_EQ(player->frameOf("PalantirBack"), 29);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons"), 29);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/PlayerMagic"), 6);
	EXPECT_EQ(player->frameOf("PalantirButtons/Buttons/Objectives"), 9);
}
