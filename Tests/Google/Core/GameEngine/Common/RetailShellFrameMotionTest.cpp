#include "GameClient/RetailShellFrameMotion.h"

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{
	AptPlace place(Int depth, Int character, const char *name, Real tx, Real alpha = 1.0f)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.translate[0] = tx;
		p.mul[3] = alpha;
		p.flags = 2u | 4u | 8u | 16u | (name[0] ? 32u : 0u);
		return p;
	}

	AptAction stopAction()
	{
		AptAction a;
		a.kind = AptAction::Kind::Stop;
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

		FrameBuilder &stop(Int frame)
		{
			frames[static_cast<size_t>(frame)].actions.push_back(stopAction());
			return *this;
		}

		AptTimeline build(const char *movie)
		{
			AptTimeline timeline = AptTimeline::fromFrames(frames, 33, labels);
			timeline.setMovieName(movie);
			return timeline;
		}
	};

	AptPlayer::Resolve resolver(const std::map<Int, const AptTimeline *> &table)
	{
		return [table](Int character) -> const AptTimeline * {
			const auto found = table.find(character);
			return found == table.end() ? nullptr : found->second;
		};
	}

	AptTimeline makeFriezeClip(const char *movie, Int openStop, Int closeStart, Int closeStop)
	{
		FrameBuilder clip(static_cast<size_t>(closeStop + 1));
		clip.label("_open", 0).label("_close", closeStart);
		for (Int f = 0; f <= closeStop; ++f)
		{
			Real alpha = 1.0f;
			if (f <= openStop)
				alpha = static_cast<Real>(f) / static_cast<Real>(openStop);
			else
				alpha = static_cast<Real>(closeStop - f) / static_cast<Real>(closeStop - closeStart);
			clip.put(f, place(1, 90, "", 512.0f, alpha));
		}
		clip.stop(openStop).stop(closeStop);
		return clip.build(movie);
	}

	class RetailShellFrameMotionTest : public ::testing::Test
	{
	protected:
		void SetUp() override
		{
			UiMotion::instance().clear();
			std::string error;
			ASSERT_TRUE(UiMotion::instance().parse(
				"UiMotion skirmish\n"
				"  Element = skirmish:. Event = Open Label = _open\n"
				"  Element = skirmish:. Event = Close Label = _close\n"
				"  Element = skirmish:Title Event = Open Label = _open\n"
				"  Element = skirmish:Title Event = Close Label = _close\n"
				"  Element = skirmish:patternShell Event = Open Label = _open\n"
				"  Element = skirmish:patternShell Event = Close Label = _close\n"
				"End\n",
				error)) << error;
		}

		void TearDown() override
		{
			UiMotion::instance().clear();
		}
	};
}

TEST_F(RetailShellFrameMotionTest, TileLayoutAnchorsAndTilesUniformlyAcrossAspectRatios)
{
	const auto fourByThree = RetailShellFrameMotion::computeLayout(1024, 768);
	EXPECT_FLOAT_EQ(fourByThree.scale, 1.0f);
	EXPECT_FLOAT_EQ(fourByThree.centerX, 0.0f);
	EXPECT_FLOAT_EQ(fourByThree.topY, 0.0f);
	EXPECT_FLOAT_EQ(fourByThree.bottomY, 0.0f);
	EXPECT_EQ(fourByThree.firstTile, 0);
	EXPECT_EQ(fourByThree.lastTile, 0);

	const auto hd = RetailShellFrameMotion::computeLayout(1920, 1080);
	EXPECT_NEAR(hd.scale, 1080.0f / 768.0f, 0.0001f);
	EXPECT_NEAR(hd.tileWidth, 1440.0f, 0.1f);
	EXPECT_NEAR(hd.centerX, 240.0f, 0.1f);
	EXPECT_FLOAT_EQ(hd.topY, 0.0f);
	EXPECT_NEAR(hd.bottomY, 0.0f, 0.1f);
	EXPECT_EQ(hd.firstTile, -1);
	EXPECT_EQ(hd.lastTile, 1);

	const auto ultrawide = RetailShellFrameMotion::computeLayout(3440, 1440);
	EXPECT_NEAR(ultrawide.scale, 1440.0f / 768.0f, 0.0001f);
	EXPECT_NEAR(ultrawide.tileWidth, 1920.0f, 0.1f);
	EXPECT_NEAR(ultrawide.centerX, 760.0f, 0.1f);
	EXPECT_EQ(ultrawide.firstTile, -1);
	EXPECT_EQ(ultrawide.lastTile, 1);

	EXPECT_TRUE(RetailShellFrameMotion::isTitleBandPlacement("Title", "25/1/5"));
	EXPECT_FALSE(RetailShellFrameMotion::isTitleBandPlacement("Title", "25/13/1"));
	EXPECT_FALSE(RetailShellFrameMotion::isTitleBandPlacement("Title/Title_Text", "25/15"));
	EXPECT_TRUE(RetailShellFrameMotion::isTitleTextPath("Title/Title_Text/Text"));
	EXPECT_TRUE(RetailShellFrameMotion::isBottomPlacement("patternShell"));
}

TEST_F(RetailShellFrameMotionTest, OpenAndCloseDriveTitleBottomAndRootSubRoots)
{
	const AptTimeline titleClip = makeFriezeClip("skirmish", 4, 5, 8);
	const AptTimeline bottomClip = makeFriezeClip("skirmish", 3, 4, 7);

	FrameBuilder root(10);
	root.label("_open", 1).label("_close", 6);
	root.put(0, place(25, 10, "Title", 0.0f));
	root.put(0, place(3, 11, "patternShell", 0.0f));
	root.stop(4).stop(9);
	const AptTimeline rootTimeline = root.build("skirmish");

	auto resolve = resolver({{10, &titleClip}, {11, &bottomClip}});
	RetailShellFrameMotion motion;
	motion.attachTitlePlayer(std::make_unique<AptPlayer>(rootTimeline, resolve), "skirmish", "skirmish");
	motion.attachBottomPlayer(std::make_unique<AptPlayer>(rootTimeline, resolve));
	motion.attachScreenPlayer(RetailShellScreen::Skirmish, std::make_unique<AptPlayer>(rootTimeline, resolve));

	motion.open(RetailShellScreen::Skirmish);
	EXPECT_EQ(motion.screenPlayer()->frameOf(""), 1);
	EXPECT_EQ(motion.titlePlayer()->frameOf("Title"), 0);
	motion.advance(33 * 2);
	EXPECT_EQ(motion.titlePlayer()->frameOf("Title"), 2);
	EXPECT_EQ(motion.bottomPlayer()->frameOf("patternShell"), 2);
	EXPECT_TRUE(motion.isOpen());
	EXPECT_FALSE(motion.isClosing());

	motion.advance(33 * 10);
	EXPECT_EQ(motion.titlePlayer()->frameOf("Title"), 4);
	EXPECT_EQ(motion.bottomPlayer()->frameOf("patternShell"), 3);
	EXPECT_EQ(motion.screenPlayer()->frameOf(""), 4);
	EXPECT_FALSE(motion.titlePlayer()->isPlaying("Title"));

	bool closedFired = false;
	motion.close([&] { closedFired = true; });
	EXPECT_TRUE(motion.isClosing());
	motion.advance(33 * 12);
	EXPECT_TRUE(closedFired);
	EXPECT_FALSE(motion.isOpen());
	EXPECT_FALSE(motion.isClosing());
	EXPECT_EQ(motion.titlePlayer()->frameOf("Title"), 8);
	EXPECT_EQ(motion.bottomPlayer()->frameOf("patternShell"), 7);
	EXPECT_EQ(motion.screenPlayer()->frameOf(""), 9);
}

TEST_F(RetailShellFrameMotionTest, MissingMovieFallsBackToOpacityTween)
{
	RetailShellFrameMotion motion;
	motion.open(RetailShellScreen::Options);
	EXPECT_FLOAT_EQ(motion.fallbackOpacity(), 0.0f);
	motion.advance(165);
	EXPECT_NEAR(motion.fallbackOpacity(), 0.5f, 0.01f);
	motion.advance(330);
	EXPECT_FLOAT_EQ(motion.fallbackOpacity(), 1.0f);

	bool closedFired = false;
	motion.close([&] { closedFired = true; });
	motion.advance(165);
	EXPECT_NEAR(motion.fallbackOpacity(), 0.5f, 0.01f);
	EXPECT_FALSE(closedFired);
	motion.advance(330);
	EXPECT_FLOAT_EQ(motion.fallbackOpacity(), 0.0f);
	EXPECT_TRUE(closedFired);
	EXPECT_FALSE(motion.isOpen());
}

TEST_F(RetailShellFrameMotionTest, ScreenSwitchClosesTheOldScreenBeforeOpeningTheNext)
{
	RetailShellFrameMotion motion;
	EXPECT_EQ(motion.request(RetailShellScreen::MainMenu), RetailShellScreen::MainMenu);
	motion.open(RetailShellScreen::MainMenu);
	EXPECT_EQ(motion.request(RetailShellScreen::MainMenu), RetailShellScreen::None);
	motion.advance(330);

	EXPECT_EQ(motion.request(RetailShellScreen::Options), RetailShellScreen::None);
	EXPECT_TRUE(motion.isClosing());
	EXPECT_EQ(motion.activeScreen(), RetailShellScreen::MainMenu);
	motion.advance(165);
	EXPECT_EQ(motion.request(RetailShellScreen::Options), RetailShellScreen::None);
	motion.advance(330);
	EXPECT_EQ(motion.request(RetailShellScreen::Options), RetailShellScreen::Options);
}

TEST_F(RetailShellFrameMotionTest, ReturningToTheClosingScreenReopensItAtOnce)
{
	RetailShellFrameMotion motion;
	motion.open(RetailShellScreen::MainMenu);
	motion.advance(330);
	EXPECT_EQ(motion.request(RetailShellScreen::Options), RetailShellScreen::None);
	EXPECT_EQ(motion.request(RetailShellScreen::MainMenu), RetailShellScreen::MainMenu);
}

TEST_F(RetailShellFrameMotionTest, CornerPiecesAnchorToTheWindowEdgesInsteadOfTiling)
{
	EXPECT_EQ(RetailShellFrameMotion::sideOf(128.0f), -1);
	EXPECT_EQ(RetailShellFrameMotion::sideOf(511.7f), 0);
	EXPECT_EQ(RetailShellFrameMotion::sideOf(896.0f), 1);

	const auto ultrawide = RetailShellFrameMotion::computeLayout(3440, 1440);
	EXPECT_FLOAT_EQ(RetailShellFrameMotion::sideOriginX(ultrawide, -1, 3440), 0.0f);
	EXPECT_NEAR(RetailShellFrameMotion::sideOriginX(ultrawide, 1, 3440), 1520.0f, 0.1f);

	const auto fourByThree = RetailShellFrameMotion::computeLayout(1024, 768);
	EXPECT_FLOAT_EQ(RetailShellFrameMotion::sideOriginX(fourByThree, -1, 1024), fourByThree.centerX);
	EXPECT_FLOAT_EQ(RetailShellFrameMotion::sideOriginX(fourByThree, 1, 1024), fourByThree.centerX);
}

TEST_F(RetailShellFrameMotionTest, AnchorRunsKeepTheMovieDepthOrder)
{
	const auto placed = [](const char *depthPath, Real x) {
		AptResolved p;
		p.depthPath = depthPath;
		p.translate[0] = x;
		return p;
	};
	const std::vector<AptResolved> list = {
		placed("1/1", 128.0f), placed("1/3", 896.0f), placed("1/5", 511.0f), placed("1/8", 511.0f),
		placed("1/9", 128.0f), placed("2/1", 511.0f),
	};
	const auto runs = RetailShellFrameMotion::anchorRuns(list, [](const AptResolved &p) -> std::optional<RetailShellAnchor> {
		if (p.depthPath == "2/1")
			return std::nullopt;
		const Int side = RetailShellFrameMotion::sideOf(p.translate[0]);
		return side < 0 ? RetailShellAnchor::Left : (side > 0 ? RetailShellAnchor::Right : RetailShellAnchor::Tiled);
	});
	ASSERT_EQ(runs.size(), 4u);
	EXPECT_EQ(runs[0].anchor, RetailShellAnchor::Left);
	EXPECT_EQ(runs[1].anchor, RetailShellAnchor::Right);
	EXPECT_EQ(runs[2].anchor, RetailShellAnchor::Tiled);
	EXPECT_EQ(runs[2].depthPaths, (std::vector<std::string>{"1/5", "1/8"}));
	EXPECT_EQ(runs[3].anchor, RetailShellAnchor::Left);
}

TEST_F(RetailShellFrameMotionTest, OnlyTheMainMenuHasNoShellFrame)
{
	EXPECT_FALSE(RetailShellFrameMotion::drawsShellFrame(RetailShellScreen::MainMenu));
	EXPECT_TRUE(RetailShellFrameMotion::drawsShellFrame(RetailShellScreen::Skirmish));
	EXPECT_TRUE(RetailShellFrameMotion::drawsShellFrame(RetailShellScreen::SaveLoad));
	EXPECT_TRUE(RetailShellFrameMotion::drawsShellFrame(RetailShellScreen::Options));
}

TEST_F(RetailShellFrameMotionTest, TheMenuMoviesBackgroundCommandIsKeptAsState)
{
	AptAction command;
	command.kind = AptAction::Kind::EngineCall;
	command.name = "SetBackground";
	command.label = "fadein";
	AptFrame first;
	first.actions.push_back(command);
	AptTimeline withCommand = AptTimeline::fromFrames({ first, AptFrame{} }, 33, {});
	withCommand.setMovieName("mainmenu");

	RetailShellFrameMotion motion;
	motion.attachScreenPlayer(RetailShellScreen::MainMenu, std::make_unique<AptPlayer>(withCommand, resolver({})));
	motion.open(RetailShellScreen::MainMenu);
	motion.takeEvents();
	EXPECT_EQ(motion.background(), "fadein");
}

TEST(RetailShellFrameMotion, OpeningTheMainMenuAsksForTheBackgroundTheMovieLeavesToTheGame)
{
	RetailShellFrameMotion motion;
	motion.open(RetailShellScreen::MainMenu);
	EXPECT_EQ(motion.background(), "fadein");
	motion.open(RetailShellScreen::Skirmish);
	EXPECT_EQ(motion.background(), "off");
}

TEST(RetailShellFrameMotion, TheMovieStageFillsTheScreenInBothDirections)
{
	const RetailStageFit wide = RetailShellFrameMotion::screenStage(1280, 720);
	EXPECT_FLOAT_EQ(wide.sx, 1.25f);
	EXPECT_FLOAT_EQ(wide.sy, 0.9375f);
	const RetailStageFit narrow = RetailShellFrameMotion::screenStage(1024, 768);
	EXPECT_FLOAT_EQ(narrow.sx, 1.0f);
	EXPECT_FLOAT_EQ(narrow.sy, 1.0f);
}
