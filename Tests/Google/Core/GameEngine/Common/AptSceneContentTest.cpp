#include "GameClient/AptContent.h"
#include "GameClient/AptPlayer.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

namespace
{
	AptPlace place(Int depth, Int character, const char *name, Real scale, Real alpha)
	{
		AptPlace p;
		p.depth = depth;
		p.character = character;
		p.instance = name;
		p.matrix[0] = scale;
		p.matrix[3] = scale;
		p.mul[3] = alpha;
		p.flags = 2u | 4u | 8u | (name[0] ? 32u : 0u);
		return p;
	}

	AptTimeline single(const AptPlace &p)
	{
		AptFrame frame;
		frame.order.push_back(0);
		frame.places.push_back(p);
		return AptTimeline::fromFrames({frame}, 33, {});
	}
}

TEST(AptSceneContent, ContentReceivesComposedTransform)
{
	const AptTimeline child = single(place(3, 5, "slot", 1.0f, 1.0f));
	const AptTimeline parent = single(place(1, 2, "kid", 2.0f, 0.5f));
	std::map<Int, const AptTimeline *> table = {{2, &child}};
	AptPlayer player(parent, [&](Int c) -> const AptTimeline * { return table.count(c) ? table[c] : nullptr; });
	player.advance(33);
	AptContentMap content;
	AptResolved received;
	Real receivedScale = 0;
	content.set("kid/slot", [&](const AptResolved &placement, Real, Real, Real scale) {
		received = placement;
		receivedScale = scale;
	});
	content.dispatch(player.displayList(), 10, 20, 1.5f, {});
	EXPECT_EQ(received.instancePath, "kid/slot");
	EXPECT_FLOAT_EQ(received.matrix[0], 2.0f);
	EXPECT_FLOAT_EQ(received.mul[3], 0.5f);
	EXPECT_FLOAT_EQ(receivedScale, 1.5f);
}

TEST(AptSceneContent, RelayoutKeepsFrame)
{
	AptFrame frame0;
	frame0.order.push_back(0);
	frame0.places.push_back(place(1, 5, "slot", 1.0f, 1.0f));
	std::vector<AptFrame> frames(6, frame0);
	const AptTimeline timeline = AptTimeline::fromFrames(frames, 33, {});
	AptPlayer player(timeline, {});
	player.advance(33 * 3);
	const Int before = player.frameOf("");
	AptContentMap content;
	std::vector<Real> scales;
	content.set("slot", [&](const AptResolved &, Real, Real, Real scale) { scales.push_back(scale); });
	content.dispatch(player.displayList(), 0, 0, 1.0f, {});
	content.dispatch(player.displayList(), 0, 0, 2.0f, {});
	EXPECT_EQ(player.frameOf(""), before);
	EXPECT_EQ(scales, (std::vector<Real>{1.0f, 2.0f}));
}

TEST(AptSceneContent, UnmappedPlacementsFallBackToArt)
{
	const AptTimeline timeline = single(place(1, 5, "plain", 1.0f, 1.0f));
	AptPlayer player(timeline, {});
	player.advance(33);
	AptContentMap content;
	int art = 0;
	content.dispatch(player.displayList(), 0, 0, 1.0f, [&](const AptResolved &) { ++art; });
	EXPECT_EQ(art, 1);
}
