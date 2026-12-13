#include "GameClient/RetailOverlayMotion.h"
#include "GameClient/UiClock.h"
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

	AptAction action(AptAction::Kind kind, const char *label = "", Int frame = -1)
	{
		AptAction a;
		a.kind = kind;
		a.label = label;
		a.frame = frame;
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

		FrameBuilder &act(Int frame, AptAction::Kind kind, const char *labelName = "", Int targetFrame = -1)
		{
			frames[static_cast<size_t>(frame)].actions.push_back(action(kind, labelName, targetFrame));
			return *this;
		}

		AptTimeline build(const char *movie)
		{
			AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
			timeline.setMovieName(movie);
			return timeline;
		}
	};

	void loadOverlayMotionTable()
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

	struct HelpBoxFixture
	{
		AptTimeline root;
		std::map<Int, AptTimeline> sprites;

		HelpBoxFixture()
		{
			sprites[2] = FrameBuilder(1)
				.put(0, place(1, 100, ""))
				.build("ingamehelpbox");

			FrameBuilder box(11);
			box.label("_hide", 0)
				.act(0, AptAction::Kind::Stop)
				.label("_show", 2)
				.act(2, AptAction::Kind::Play)
				.put(2, place(1, 2, "content"))
				.act(3, AptAction::Kind::Scripted)
				.act(4, AptAction::Kind::Scripted)
				.label("loop", 5)
				.act(5, AptAction::Kind::Scripted)
				.act(6, AptAction::Kind::Scripted)
				.label("loopFade", 7)
				.act(7, AptAction::Kind::Scripted)
				.act(8, AptAction::Kind::Scripted)
				.label("_sampleWidth", 9)
				.act(9, AptAction::Kind::Scripted)
				.act(10, AptAction::Kind::Stop);
			sprites[35] = box.build("ingamehelpbox");

			root = FrameBuilder(1)
				.put(0, place(1, 35, "box"))
				.build("ingamehelpbox");
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int character) -> const AptTimeline * {
				const auto found = sprites.find(character);
				return found == sprites.end() ? nullptr : &found->second;
			});
		}
	};

	struct NotificationFixture
	{
		AptTimeline root;
		std::map<Int, AptTimeline> sprites;

		NotificationFixture()
		{
			sprites[3] = FrameBuilder(1).put(0, place(1, 100, "")).build("ingamenotificationbox");
			sprites[46] = FrameBuilder(1).put(0, place(1, 101, "")).build("libingameui");

			FrameBuilder icon(25);
			icon.label("_init", 0)
				.act(0, AptAction::Kind::Stop)
				.label("_open", 9)
				.act(9, AptAction::Kind::Play)
				.put(9, place(1, 46, "icon"))
				.act(24, AptAction::Kind::Stop);
			sprites[48] = icon.build("ingamenotificationbox");

			FrameBuilder closeBtn(55);
			closeBtn.label("_disable", 0)
				.act(5, AptAction::Kind::Stop)
				.label("_up", 11)
				.act(20, AptAction::Kind::Stop)
				.label("_over", 21)
				.act(30, AptAction::Kind::Stop)
				.label("_rollOut", 31)
				.act(40, AptAction::Kind::GotoPlay, "_up")
				.label("_down", 41)
				.act(54, AptAction::Kind::GotoPlay, "_up");
			sprites[72] = closeBtn.build("ingamenotificationbox");

			FrameBuilder box(28);
			box.label("_hide", 0)
				.act(0, AptAction::Kind::Scripted)
				.label("_open", 9)
				.act(9, AptAction::Kind::Play)
				.put(9, place(24, 3, "content"))
				.put(10, place(28, 48, "IconClip"))
				.put(10, place(40, 72, "closeButton"))
				.act(10, AptAction::Kind::Scripted)
				.act(11, AptAction::Kind::Scripted)
				.label("loop", 12)
				.act(12, AptAction::Kind::Scripted)
				.act(13, AptAction::Kind::Scripted)
				.label("loopGlowFade", 14)
				.act(14, AptAction::Kind::Scripted)
				.act(15, AptAction::Kind::Scripted)
				.label("_show", 16)
				.act(16, AptAction::Kind::Scripted)
				.act(24, AptAction::Kind::Stop)
				.label("_close", 25)
				.act(25, AptAction::Kind::Scripted)
				.label("loopFade", 26)
				.act(26, AptAction::Kind::Scripted)
				.act(27, AptAction::Kind::Scripted);
			sprites[76] = box.build("ingamenotificationbox");

			root = FrameBuilder(1)
				.put(0, place(7, 76, "box"))
				.build("ingamenotificationbox");
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int character) -> const AptTimeline * {
				const auto found = sprites.find(character);
				return found == sprites.end() ? nullptr : &found->second;
			});
		}
	};

	struct ClockFixture
	{
		AptTimeline root;
		std::map<Int, AptTimeline> sprites;

		ClockFixture()
		{
			sprites[5] = FrameBuilder(1).put(0, place(1, 4, "")).build("acttime");
			sprites[6] = FrameBuilder(1).put(0, place(1, 2, "")).build("acttime");

			FrameBuilder clock(31);
			clock.put(0, place(4, 5, ""))
				.put(0, place(5, 6, "time4", 39.0f))
				.put(0, place(6, 6, "time3", 47.0f))
				.put(0, place(7, 6, "doubledot", 55.0f))
				.put(0, place(8, 6, "time2", 63.0f))
				.put(0, place(9, 6, "time1", 71.0f))
				.act(30, AptAction::Kind::GotoPlay, "", 0);
			root = clock.build("acttime");
		}

		AptPlayer makePlayer()
		{
			return AptPlayer(root, [this](Int character) -> const AptTimeline * {
				const auto found = sprites.find(character);
				return found == sprites.end() ? nullptr : &found->second;
			});
		}
	};
}

TEST(RetailHudMotionOverlays, TooltipShowHideAndReplaceWhileShowing)
{
	loadOverlayMotionTable();
	HelpBoxFixture fixture;
	AptPlayer player = fixture.makePlayer();
	RetailTooltipMotion motion;
	motion.attach(player);

	EXPECT_FALSE(motion.isVisible());
	EXPECT_EQ(player.frameOf("box"), 0);
	EXPECT_FLOAT_EQ(motion.frameAlpha(), 0.0f);

	motion.show(player, false);
	EXPECT_TRUE(motion.isVisible());
	EXPECT_FLOAT_EQ(motion.glowAlpha(player), 1.0f);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 2);

	motion.advance(player, 660);
	EXPECT_FLOAT_EQ(motion.frameAlpha(), 1.0f);
	EXPECT_FLOAT_EQ(motion.textAlpha(), 1.0f);
	EXPECT_FLOAT_EQ(motion.glowAlpha(player), 0.0f);
	EXPECT_FALSE(player.isPlaying("box"));

	motion.show(player, true);
	EXPECT_TRUE(motion.isVisible());
	EXPECT_FLOAT_EQ(motion.frameAlpha(), 0.0f);
	EXPECT_FLOAT_EQ(motion.glowAlpha(player), 1.0f);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 2);
	EXPECT_TRUE(player.isPlaying("box"));

	motion.hide(player);
	EXPECT_FALSE(motion.isVisible());
	EXPECT_FLOAT_EQ(motion.frameAlpha(), 0.0f);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 0);
}

TEST(RetailHudMotionOverlays, NotificationShowHideAndReplaceWhileShowing)
{
	loadOverlayMotionTable();
	NotificationFixture fixture;
	AptPlayer player = fixture.makePlayer();
	RetailNotificationMotion motion;
	motion.attach(player);

	EXPECT_FALSE(motion.isVisible());
	EXPECT_EQ(player.frameOf("box"), 0);

	motion.open(player, false);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Opening);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 9);

	motion.advance(player, 66);
	EXPECT_GE(player.frameOf("box/IconClip"), 9);

	motion.setCloseButton(player, true, true, false);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box/closeButton"), 21);
	motion.setCloseButton(player, true, true, true);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box/closeButton"), 41);
	motion.setCloseButton(player, true, false, false);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box/closeButton"), 31);

	motion.advance(player, 990);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Showing);
	EXPECT_FLOAT_EQ(motion.boxOpacity(player), 1.0f);
	EXPECT_FLOAT_EQ(motion.glowAlpha(player), 0.0f);

	motion.open(player, true);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Opening);
	EXPECT_FLOAT_EQ(motion.glowAlpha(player), 1.0f);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 9);

	motion.advance(player, 990);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Showing);

	motion.close(player);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Closing);
	motion.advance(player, 33);
	EXPECT_EQ(player.frameOf("box"), 25);

	motion.advance(player, 99);
	EXPECT_LT(motion.boxOpacity(player), 1.0f);

	motion.advance(player, 660);
	EXPECT_EQ(motion.phase(), RetailNotificationPhase::Hidden);
	EXPECT_FALSE(motion.isVisible());
	EXPECT_EQ(player.frameOf("box"), 0);
}

TEST(RetailHudMotionOverlays, ClockTicksWhilePaused)
{
	ClockFixture fixture;
	AptPlayer player = fixture.makePlayer();
	RetailClockMotion motion;
	motion.setVisible(true);
	motion.setElapsedSeconds(125);

	EXPECT_EQ(motion.digitFor("time4"), '0');
	EXPECT_EQ(motion.digitFor("time3"), '2');
	EXPECT_EQ(motion.digitFor("doubledot"), ':');
	EXPECT_EQ(motion.digitFor("time2"), '0');
	EXPECT_EQ(motion.digitFor("time1"), '5');

	UiClock &clock = UiClock::instance();
	clock.setMode(UiClock::Mode::Step, 33);
	const Int frameBefore = player.frameOf("");
	for (Int i = 0; i < 10; ++i)
	{
		clock.tick();
		motion.advance(player, clock.elapsedSinceLastTick());
	}
	EXPECT_NE(player.frameOf(""), frameBefore);
	EXPECT_EQ(motion.uiElapsedMs(), 330u);
	EXPECT_EQ(motion.digitFor("time3"), '2');
	EXPECT_EQ(motion.digitFor("time1"), '5');

	for (Int i = 0; i < 35; ++i)
	{
		clock.tick();
		motion.advance(player, clock.elapsedSinceLastTick());
	}
	EXPECT_GE(player.frameOf(""), 0);
	EXPECT_LT(player.frameOf(""), 31);
	EXPECT_EQ(motion.uiElapsedMs(), 1485u);
	clock.setMode(UiClock::Mode::Real, 0);
}
