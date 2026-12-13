#include "GameClient/UiMotion.h"
#include "GameClient/UiMotionHandlers.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace
{
	AptPlace place(Int depth, Int character, const char *name, Real tx)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.translate[0] = tx;
		p.flags = 2u | 4u | 8u | (name[0] ? 32u : 0u);
		return p;
	}

	AptAction action(AptAction::Kind kind)
	{
		AptAction a;
		a.kind = kind;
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

		FrameBuilder &act(Int frame, AptAction::Kind kind)
		{
			frames[static_cast<size_t>(frame)].actions.push_back(action(kind));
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
			auto found = table.find(character);
			return found == table.end() ? nullptr : found->second;
		};
	}

	AptTimeline segmentClip()
	{
		FrameBuilder clip(8);
		clip.label("_hide", 1).label("_show", 4).label("_2", 6);
		for (Int f = 0; f < 8; ++f)
			clip.put(f, place(1, 9, "", Real(f)));
		clip.act(2, AptAction::Kind::Stop).act(5, AptAction::Kind::Stop).act(7, AptAction::Kind::Stop);
		return clip.build("m");
	}

	class UiMotionHandlersTest : public ::testing::Test
	{
	protected:
		void SetUp() override { UiMotion::instance().clear(); }
		void TearDown() override { UiMotion::instance().clear(); }
	};
}

TEST_F(UiMotionHandlersTest, ConditionalPlayOnSelectedChoosesTheLabel)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse("UiMotion S\n  Handler = m:.:1 Name = PlayChildIfSelected Args = Hl _hide _show\nEnd\n", error)) << error;
	for (const bool selected : {true, false})
	{
		const AptTimeline clip = segmentClip();
		FrameBuilder root(1);
		root.put(0, place(1, 3, "Hl", 0)).act(0, AptAction::Kind::Scripted);
		const AptTimeline rootTimeline = root.build("m");
		AptPlayer player(rootTimeline, resolver({{3, &clip}}));
		player.setScriptedHook(UiMotionHandlers::hookFor([selected] {
			UiMotionState state;
			state.selected = selected;
			return state;
		}));
		player.advance(33 * 12);
		EXPECT_EQ(player.frameOf("Hl"), selected ? 2 : 5);
		EXPECT_FALSE(player.isPlaying("Hl"));
	}
}

TEST_F(UiMotionHandlersTest, ComputedLabelFromACount)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse("UiMotion S\n  Handler = m:.:1 Name = GotoByCount Args = Hl _\nEnd\n", error)) << error;
	const AptTimeline clip = segmentClip();
	FrameBuilder root(1);
	root.put(0, place(1, 3, "Hl", 0)).act(0, AptAction::Kind::Scripted);
	const AptTimeline rootTimeline = root.build("m");
	AptPlayer player(rootTimeline, resolver({{3, &clip}}));
	player.setScriptedHook(UiMotionHandlers::hookFor([] {
		UiMotionState state;
		state.count = 2;
		return state;
	}));
	player.advance(33 * 12);
	EXPECT_EQ(player.frameOf("Hl"), 7);
}

TEST_F(UiMotionHandlersTest, ComputedDelayLoopsUntilTheCounterRunsOut)
{
	FrameBuilder timeline(8);
	timeline.label("_loop", 1).label("_stop", 5);
	timeline.act(6, AptAction::Kind::Stop);
	const AptTimeline built = timeline.build("m");
	AptPlayer player(built, resolver({}));
	const std::vector<std::string> start = {"count", "3"};
	const std::vector<std::string> loop = {"count", "_loop", "_stop"};
	UiMotionState state;
	state.args = &start;
	(*UiMotionHandlers::find("SetCounter"))(player, state);
	state.args = &loop;
	(*UiMotionHandlers::find("DecrementLoopCounter"))(player, state);
	player.advance(33);
	EXPECT_EQ(player.frameOf(""), 1);
	(*UiMotionHandlers::find("DecrementLoopCounter"))(player, state);
	player.advance(33);
	EXPECT_EQ(player.frameOf(""), 1);
	(*UiMotionHandlers::find("DecrementLoopCounter"))(player, state);
	EXPECT_EQ(player.variable("", "count").value_or(9), 0);
	player.advance(33 * 20);
	EXPECT_EQ(player.frameOf(""), 6);
	EXPECT_FALSE(player.isPlaying(""));
}

TEST_F(UiMotionHandlersTest, AlphaRampStepsEachFrameAndStopsAtTheLimit)
{
	FrameBuilder timeline(2);
	timeline.put(0, place(1, 9, "", 0));
	const AptTimeline built = timeline.build("m");
	AptPlayer player(built, resolver({}));
	const std::vector<std::string> args = {"rot", "20", "100", "0"};
	UiMotionState state;
	state.args = &args;
	(*UiMotionHandlers::find("AlphaRamp"))(player, state);
	player.advance(33 * 3);
	EXPECT_FLOAT_EQ(player.alphaRamp("rot").value_or(-1), 60.0f);
	player.advance(33 * 10);
	EXPECT_FLOAT_EQ(player.alphaRamp("rot").value_or(-1), 100.0f);
}

TEST_F(UiMotionHandlersTest, FadeLoopRunsWhileTheCounterIsPositive)
{
	FrameBuilder timeline(8);
	timeline.label("loopFade", 1).label("_hide", 4);
	timeline.act(5, AptAction::Kind::Stop);
	const AptTimeline built = timeline.build("m");
	AptPlayer player(built, resolver({}));
	const std::vector<std::string> counter = {"alphaNum", "30", "alphaFactor", "18"};
	const std::vector<std::string> step = {"alphaNum", "alphaFactor"};
	const std::vector<std::string> loop = {"alphaNum", "loopFade", "_hide"};
	UiMotionState state;
	state.args = &counter;
	(*UiMotionHandlers::find("SetCounter"))(player, state);
	int passes = 0;
	while (player.variable("", "alphaNum").value_or(0) > 0 && passes < 10)
	{
		state.args = &step;
		(*UiMotionHandlers::find("FadeStep"))(player, state);
		state.args = &loop;
		(*UiMotionHandlers::find("FadeLoop"))(player, state);
		player.advance(33);
		++passes;
	}
	EXPECT_EQ(passes, 2);
	state.args = &loop;
	(*UiMotionHandlers::find("FadeLoop"))(player, state);
	player.advance(33 * 20);
	EXPECT_EQ(player.frameOf(""), 5);
}

TEST_F(UiMotionHandlersTest, UnboundOrApproximatedActionsAreSkipped)
{
	EXPECT_NE(UiMotionHandlers::find("PlayChild"), nullptr);
	EXPECT_EQ(UiMotionHandlers::find("BoxEase"), nullptr);
	EXPECT_TRUE(UiMotionHandlers::isTriggerDriven("ChildLabelSetters"));
	EXPECT_FALSE(UiMotionHandlers::isTriggerDriven("PlayChild"));
	FrameBuilder root(1);
	root.act(0, AptAction::Kind::Scripted);
	const AptTimeline built = root.build("m");
	AptPlayer player(built, resolver({}));
	player.setScriptedHook(UiMotionHandlers::hookFor([] { return UiMotionState(); }));
	player.advance(33 * 3);
	EXPECT_EQ(player.scriptedCount(), 1u);
}

TEST_F(UiMotionHandlersTest, ShellButtonReleaseEndAndPlaySound)
{
	FrameBuilder clip(10);
	clip.label("_up", 1).label("_over", 4).label("_exit", 7);
	clip.act(2, AptAction::Kind::Stop).act(5, AptAction::Kind::Stop).act(8, AptAction::Kind::Stop);
	const AptTimeline built = clip.build("mainmenu");
	AptPlayer player(built, resolver({}));
	const std::vector<std::string> soundArgs = {"Gui_ShellMapSelect"};
	UiMotionState state;
	state.args = &soundArgs;
	(*UiMotionHandlers::find("PlaySound"))(player, state);
	const auto events = player.takeEvents();
	ASSERT_EQ(events.size(), 1u);
	EXPECT_EQ(events[0].kind, AptAction::Kind::Sound);
	EXPECT_EQ(events[0].name, "Gui_ShellMapSelect");

	const std::vector<std::string> releaseArgs = {"_over", "_up", "_exit"};
	state.args = &releaseArgs;
	state.selected = true;
	state.hovered = true;
	(*UiMotionHandlers::find("ButtonReleaseEnd"))(player, state);
	player.advance(33 * 10);
	EXPECT_EQ(player.frameOf(""), 5);

	state.hovered = false;
	(*UiMotionHandlers::find("ButtonReleaseEnd"))(player, state);
	player.advance(33 * 10);
	EXPECT_EQ(player.frameOf(""), 2);

	state.label = "_exit";
	(*UiMotionHandlers::find("ButtonReleaseEnd"))(player, state);
	player.advance(33 * 10);
	EXPECT_EQ(player.frameOf(""), 8);
}

TEST_F(UiMotionHandlersTest, ShellNavHandlersFirstRevealAndHideSiblings)
{
	FrameBuilder childClip(8);
	childClip.label("_reveal", 1).label("_up", 4).label("_over", 6);
	childClip.act(2, AptAction::Kind::Stop).act(5, AptAction::Kind::Stop).act(7, AptAction::Kind::Stop);
	const AptTimeline button = childClip.build("mainmenu");

	FrameBuilder navClip(4);
	navClip.label("_hide", 2);
	navClip.put(0, place(1, 3, "OpenButton", 0));
	navClip.act(3, AptAction::Kind::Stop);
	const AptTimeline nav = navClip.build("mainmenu");

	FrameBuilder rootClip(2);
	rootClip.put(0, place(1, 4, "SoloPlayNav", 0));
	rootClip.put(0, place(2, 4, "OptionsNav", 0));
	const AptTimeline root = rootClip.build("mainmenu");

	AptPlayer player(root, resolver({{3, &button}, {4, &nav}}));
	player.advance(33);

	const std::vector<std::string> onceArgs = {"OpenButton", "_reveal", "_up"};
	UiMotionState state;
	state.path = "SoloPlayNav";
	state.args = &onceArgs;
	(*UiMotionHandlers::find("PlayChildOnceThenStop"))(player, state);
	player.advance(33 * 6);
	EXPECT_EQ(player.frameOf("SoloPlayNav/OpenButton"), 2);
	EXPECT_FALSE(player.isPlaying("SoloPlayNav"));

	(*UiMotionHandlers::find("PlayChildOnceThenStop"))(player, state);
	player.advance(33 * 6);
	EXPECT_EQ(player.frameOf("SoloPlayNav/OpenButton"), 5);

	const std::vector<std::string> openArgs = {"OpenButton", "_over", "_hide", "OptionsNav"};
	state.args = &openArgs;
	(*UiMotionHandlers::find("PlayChildAndHideSiblings"))(player, state);
	player.advance(33 * 6);
	EXPECT_EQ(player.frameOf("SoloPlayNav/OpenButton"), 7);
	EXPECT_EQ(player.frameOf("OptionsNav"), 2);
	EXPECT_FALSE(player.isPlaying("OptionsNav"));
}

TEST_F(UiMotionHandlersTest, ShellConditionalGotoAndEmptyLabelClose)
{
	const AptTimeline child = segmentClip();
	FrameBuilder root(8);
	root.label("_noTip", 4).label("_save", 6);
	root.put(0, place(1, 3, "Title", 0));
	root.act(5, AptAction::Kind::Stop).act(7, AptAction::Kind::Stop);
	const AptTimeline rootBuilt = root.build("options");
	AptPlayer player(rootBuilt, resolver({{3, &child}}));
	player.advance(33);

	const std::vector<std::string> tipArgs = {"continue", "_noTip"};
	UiMotionState state;
	state.selected = false;
	state.args = &tipArgs;
	(*UiMotionHandlers::find("GotoIfSelected"))(player, state);
	player.advance(33 * 6);
	EXPECT_EQ(player.frameOf(""), 5);

	const std::vector<std::string> closeArgs = {"_hide", "Title"};
	state.label = "";
	state.args = &closeArgs;
	(*UiMotionHandlers::find("PlayChildrenIfEmptyLabel"))(player, state);
	player.advance(33 * 6);
	EXPECT_EQ(player.frameOf("Title"), 2);

	const std::vector<std::string> waitArgs = {"Count", "300"};
	state.args = &waitArgs;
	(*UiMotionHandlers::find("WaitFrames"))(player, state);
	EXPECT_FLOAT_EQ(player.variable("", "Count").value_or(0), 300.0f);
	EXPECT_FALSE(player.isPlaying(""));
}
