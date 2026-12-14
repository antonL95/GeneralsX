#include "GameClient/AptPlayer.h"

#include <gtest/gtest.h>

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace
{
	AptPlace place(Int depth, Int character, const char *name, Real tx, bool move, Real alpha = 1.0f)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.translate[0] = tx;
		p.mul[3] = alpha;
		p.flags = (move ? 1u : 2u) | 4u | 8u | (name[0] ? 32u : 0u);
		if (move)
			p.flags &= ~2u;
		return p;
	}

	AptAction action(AptAction::Kind kind, const char *target = "", const char *label = "", const char *name = "")
	{
		AptAction a;
		a.kind = kind;
		a.target = target;
		a.label = label;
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

		FrameBuilder &act(Int frame, const AptAction &a)
		{
			frames[static_cast<size_t>(frame)].actions.push_back(a);
			return *this;
		}

		AptTimeline build() { return AptTimeline::fromFrames(frames, 33, labels); }
	};

	AptPlayer::Resolve resolver(const std::map<Int, const AptTimeline *> &table)
	{
		return [table](Int character) -> const AptTimeline * {
			auto found = table.find(character);
			return found == table.end() ? nullptr : found->second;
		};
	}
}

TEST(AptPlayer, PlaysUntilStop)
{
	FrameBuilder b(8);
	b.label("_over", 2);
	for (Int f = 0; f < 8; ++f)
		b.put(f, place(1, 7, "", Real(f), f != 0));
	b.act(5, action(AptAction::Kind::Stop));
	const AptTimeline timeline = b.build();
	AptPlayer player(timeline, resolver({}));
	player.placeAtRest("");
	player.play("", "_over");
	player.advance(33 * 20);
	EXPECT_EQ(player.frameOf(""), 5);
	EXPECT_FALSE(player.isPlaying(""));
	ASSERT_EQ(player.displayList().size(), 1u);
	EXPECT_FLOAT_EQ(player.displayList()[0].translate[0], 5.0f);
}

TEST(AptPlayer, NestedSpritesAdvanceIndependently)
{
	FrameBuilder child(3);
	for (Int f = 0; f < 3; ++f)
		child.put(f, place(1, 9, "", Real(f), f != 0));
	const AptTimeline childTimeline = child.build();
	FrameBuilder parent(12);
	parent.put(0, place(1, 2, "kid", 0, false));
	parent.act(11, action(AptAction::Kind::Stop));
	parent.label("_go", 0);
	const AptTimeline parentTimeline = parent.build();
	AptPlayer player(parentTimeline, resolver({{2, &childTimeline}}));
	player.play("", "_go");
	std::vector<Int> frames;
	for (int i = 0; i < 7; ++i)
	{
		player.advance(33);
		frames.push_back(player.frameOf("kid"));
	}
	EXPECT_EQ(frames, (std::vector<Int>{0, 1, 2, 0, 1, 2, 0}));
}

TEST(AptPlayer, GotoPlayOnParentJumps)
{
	FrameBuilder child(3);
	child.act(1, action(AptAction::Kind::GotoPlay, "_parent", "_up"));
	const AptTimeline childTimeline = child.build();
	FrameBuilder parent(8);
	parent.put(0, place(1, 2, "kid", 0, false));
	parent.label("_up", 5);
	parent.act(6, action(AptAction::Kind::Stop));
	const AptTimeline parentTimeline = parent.build();
	AptPlayer player(parentTimeline, resolver({{2, &childTimeline}}));
	player.advance(33);
	player.advance(33);
	EXPECT_EQ(player.frameOf(""), 1);
	player.advance(33);
	EXPECT_EQ(player.frameOf(""), 5);
}

TEST(AptPlayer, InterruptedOverEndsInRollOut)
{
	FrameBuilder b(10);
	b.label("_up", 0).label("_over", 1).label("_rollOut", 5);
	b.put(0, place(1, 3, "", 0, false, 1.0f));
	for (Int f = 1; f <= 3; ++f)
		b.put(f, place(1, 3, "", Real(f), true, 0.5f));
	b.act(3, action(AptAction::Kind::Stop));
	for (Int f = 5; f <= 7; ++f)
		b.put(f, place(1, 3, "", Real(f), true, 0.25f));
	b.act(7, action(AptAction::Kind::Stop));
	const AptTimeline timeline = b.build();
	AptPlayer player(timeline, resolver({}));
	player.placeAtRest("");
	player.play("", "_over");
	player.advance(33);
	player.play("", "_rollOut");
	player.advance(33 * 12);
	EXPECT_EQ(player.frameOf(""), 7);
	ASSERT_EQ(player.displayList().size(), 1u);
	EXPECT_FLOAT_EQ(player.displayList()[0].mul[3], 0.25f);
	EXPECT_FLOAT_EQ(player.displayList()[0].translate[0], 7.0f);
}

TEST(AptPlayer, SoundActionsBecomeEvents)
{
	FrameBuilder b(3);
	b.act(1, action(AptAction::Kind::Sound, "", "Gui_Click", "Gui_Click"));
	b.act(2, action(AptAction::Kind::EngineCall, "", "arg", "Notify"));
	const AptTimeline timeline = b.build();
	AptPlayer player(timeline, resolver({}));
	player.advance(33 * 3);
	const auto events = player.takeEvents();
	ASSERT_EQ(events.size(), 2u);
	EXPECT_EQ(events[0].kind, AptAction::Kind::Sound);
	EXPECT_EQ(events[0].name, "Gui_Click");
	EXPECT_EQ(events[1].name, "Notify");
	EXPECT_TRUE(player.takeEvents().empty());
}

TEST(AptPlayer, ScriptedActionsAreSkippedAndCounted)
{
	FrameBuilder b(3);
	b.act(1, action(AptAction::Kind::Scripted));
	b.act(1, action(AptAction::Kind::Scripted));
	b.act(2, action(AptAction::Kind::Stop));
	const AptTimeline timeline = b.build();
	AptPlayer player(timeline, resolver({}));
	player.advance(33 * 10);
	EXPECT_EQ(player.scriptedCount(), 2u);
	EXPECT_EQ(player.frameOf(""), 2);
}

TEST(AptPlayer, StallCatchesUpWithoutSkippingStop)
{
	FrameBuilder b(10);
	b.act(4, action(AptAction::Kind::Stop));
	const AptTimeline timeline = b.build();
	AptPlayer player(timeline, resolver({}));
	player.advance(500);
	EXPECT_EQ(player.frameOf(""), 4);
}

TEST(AptPlayer, UnnamedSpritesAreAddressedByTheirDepthName)
{
	FrameBuilder child(2);
	child.label("_off", 1);
	child.act(0, action(AptAction::Kind::Stop)).act(1, action(AptAction::Kind::Stop));
	const AptTimeline childTimeline = child.build();
	FrameBuilder parent(1);
	parent.put(0, place(4, 2, "", 0, false));
	parent.act(0, action(AptAction::Kind::Stop));
	const AptTimeline parentTimeline = parent.build();
	AptPlayer player(parentTimeline, resolver({{2, &childTimeline}}));
	player.step();
	ASSERT_EQ(player.frameOf("@4"), 0);
	player.gotoAndStop("@4", "_off");
	player.step();
	EXPECT_EQ(player.frameOf("@4"), 1);
}

namespace
{
	struct LatePlacement
	{
		AptTimeline kid;
		AptTimeline holder;
		AptTimeline root;

		LatePlacement()
		{
			FrameBuilder k(12);
			k.label("_active", 0).label("_passive", 4).label("_third", 8);
			k.act(3, action(AptAction::Kind::Stop)).act(7, action(AptAction::Kind::Stop)).act(11, action(AptAction::Kind::Stop));
			kid = k.build();
			FrameBuilder h(8);
			h.label("_hide", 0).label("_show", 1);
			h.put(5, place(1, 3, "kid", 0, false));
			h.act(0, action(AptAction::Kind::Stop)).act(7, action(AptAction::Kind::Stop));
			holder = h.build();
			FrameBuilder r(1);
			r.put(0, place(1, 2, "holder", 0, false));
			r.act(0, action(AptAction::Kind::Stop));
			root = r.build();
		}

		AptPlayer::Resolve table() const { return resolver({{2, &holder}, {3, &kid}}); }
	};

	void steps(AptPlayer &player, int count)
	{
		for (int i = 0; i < count; ++i)
			player.advance(33);
	}
}

TEST(AptPlayer, ARequestOnAnUnplacedSpriteLandsWhenTheMoviePlacesIt)
{
	const LatePlacement movie;
	AptPlayer player(movie.root, movie.table());
	player.play("holder", "_show");
	player.play("holder/kid", "_passive");
	steps(player, 20);
	EXPECT_EQ(player.frameOf("holder/kid"), 7);

	AptPlayer stopped(movie.root, movie.table());
	stopped.play("holder", "_show");
	stopped.gotoAndStop("holder/kid", "_third");
	steps(stopped, 20);
	EXPECT_EQ(stopped.frameOf("holder/kid"), 8);
}

TEST(AptPlayer, TheNewestRequestOnAnUnplacedSpriteWins)
{
	const LatePlacement movie;
	AptPlayer player(movie.root, movie.table());
	player.play("holder", "_show");
	player.play("holder/kid", "_passive");
	player.play("holder/kid", "_third");
	steps(player, 20);
	EXPECT_EQ(player.frameOf("holder/kid"), 11);
}

TEST(AptPlayer, AJumpOnAnAncestorDropsThePendingRequest)
{
	const LatePlacement movie;
	AptPlayer player(movie.root, movie.table());
	player.play("holder/kid", "_passive");
	player.play("holder", "_show");
	steps(player, 20);
	EXPECT_EQ(player.frameOf("holder/kid"), 3);
}

TEST(AptPlayer, AStateRequestDoesNotRestartAndReplaysOnANewSprite)
{
	const LatePlacement movie;
	AptPlayer player(movie.root, movie.table());
	player.playState("holder", "_show");
	player.playState("holder/kid", "_passive");
	EXPECT_EQ(player.requestedLabel("holder/kid"), "_passive");
	steps(player, 20);
	ASSERT_EQ(player.frameOf("holder/kid"), 7);
	player.playState("holder/kid", "_passive");
	steps(player, 1);
	EXPECT_EQ(player.frameOf("holder/kid"), 7);
	EXPECT_FALSE(player.isPlaying("holder/kid"));

	player.play("holder", "_hide");
	steps(player, 2);
	ASSERT_EQ(player.frameOf("holder/kid"), -1);
	EXPECT_EQ(player.requestedLabel("holder/kid"), "");
	player.playState("holder", "_show");
	player.playState("holder/kid", "_passive");
	steps(player, 20);
	EXPECT_EQ(player.frameOf("holder/kid"), 7);
}

TEST(AptPlayer, PlayFrameAndStopFrameDriveUnlabelledClips)
{
	FrameBuilder arrow(30);
	arrow.act(0, action(AptAction::Kind::Stop)).act(29, action(AptAction::Kind::Stop));
	const AptTimeline arrowTimeline = arrow.build();
	FrameBuilder holder(4);
	holder.label("_hide", 0).label("_show", 1);
	holder.put(2, place(1, 3, "arrow", 0, false));
	holder.act(0, action(AptAction::Kind::Stop)).act(3, action(AptAction::Kind::Stop));
	const AptTimeline holderTimeline = holder.build();
	FrameBuilder root(1);
	root.put(0, place(1, 2, "holder", 0, false));
	root.act(0, action(AptAction::Kind::Stop));
	const AptTimeline rootTimeline = root.build();

	AptPlayer player(rootTimeline, resolver({{2, &holderTimeline}, {3, &arrowTimeline}}));
	player.play("holder", "_show");
	player.playFrame("holder/arrow", 2);
	steps(player, 40);
	EXPECT_EQ(player.frameOf("holder/arrow"), 29);
	EXPECT_FALSE(player.isPlaying("holder/arrow"));

	player.stopFrame("holder/arrow", 1);
	steps(player, 1);
	EXPECT_EQ(player.frameOf("holder/arrow"), 0);
	EXPECT_FALSE(player.isPlaying("holder/arrow"));

	player.playFrame("holder/arrow", 2);
	steps(player, 40);
	EXPECT_EQ(player.frameOf("holder/arrow"), 29);
}
