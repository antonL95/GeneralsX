#include "GameClient/AptContent.h"
#include "GameClient/AptPlayer.h"
#include "GameClient/AptTimeline.h"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <cstring>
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

namespace
{
	struct AptBlob
	{
		std::vector<uint8_t> bytes;

		size_t align()
		{
			while (bytes.size() % 4)
				bytes.push_back(0);
			return bytes.size();
		}

		size_t u32(uint32_t value)
		{
			const size_t at = align();
			for (int i = 0; i < 4; ++i)
				bytes.push_back(uint8_t(value >> (8 * i)));
			return at;
		}

		size_t f32(float value)
		{
			uint32_t bits = 0;
			std::memcpy(&bits, &value, 4);
			return u32(bits);
		}

		size_t cstr(const std::string &text)
		{
			const size_t at = align();
			bytes.insert(bytes.end(), text.begin(), text.end());
			bytes.push_back(0);
			return at;
		}

		void patch(size_t at, uint32_t value)
		{
			for (int i = 0; i < 4; ++i)
				bytes[at + i] = uint8_t(value >> (8 * i));
		}
	};

	size_t writePool(AptBlob &b, const std::vector<uint32_t> &indices)
	{
		const size_t table = b.align();
		for (uint32_t idx : indices)
			b.u32(idx);
		const size_t start = b.align();
		b.bytes.push_back(0x88);
		b.align();
		b.u32(static_cast<uint32_t>(indices.size()));
		b.u32(static_cast<uint32_t>(table));
		return start;
	}

	size_t writeSetRgbAction(AptBlob &b, const std::vector<uint32_t> &poolIndices, bool addStop)
	{
		const size_t start = writePool(b, poolIndices);
		const uint8_t ops[] = {
			0xA2, 0, 0x70, 0x5A, 0xA2, 1, 0x40, 0x1D,
			0xA2, 2, 0xAE, 3, 0xAF, 4, 0x47, 0x5A,
			0xAE, 0, 0xB2, 5
		};
		b.bytes.insert(b.bytes.end(), std::begin(ops), std::end(ops));
		if (addStop)
			b.bytes.push_back(0x07);
		b.bytes.push_back(0x00);
		return start;
	}

	size_t writePlaceItem(AptBlob &b, uint32_t depth, uint32_t character, const char *name, uint32_t eventsOffset)
	{
		const size_t nameOff = name && name[0] ? b.cstr(name) : 0;
		const uint32_t flags = 2u | (nameOff ? 32u : 0u) | (eventsOffset ? 128u : 0u);
		const size_t ptr = b.u32(3);
		b.u32(flags);
		b.u32(depth);
		b.u32(character);
		b.f32(1.0f);
		b.f32(0.0f);
		b.f32(0.0f);
		b.f32(1.0f);
		b.f32(0.0f);
		b.f32(0.0f);
		b.u32(0xFFFFFFFFu);
		b.u32(0);
		b.u32(0);
		b.u32(static_cast<uint32_t>(nameOff));
		b.u32(0);
		b.u32(eventsOffset);
		return ptr;
	}
}

TEST(AptSceneContent, FrameColorsApplyToLoadEventAndSpriteAction)
{
	AptBlob c;
	const char cHeader[] = "Apt constant file\x1A\0\0";
	c.bytes.insert(c.bytes.end(), cHeader, cHeader + 20);
	const size_t rootPatch = c.u32(0);
	const std::vector<std::string> strings = {
		"colorAngmarLines", "74808E", "colorGadgetBox", "colorInnerFrameA",
		"cBox", "Color", "0x", "_root", "setRGB"
	};
	c.u32(static_cast<uint32_t>(strings.size()));
	c.u32(0);
	const size_t entryTable = c.bytes.size();
	for (size_t i = 0; i < strings.size(); ++i)
	{
		c.u32(1);
		c.u32(0);
	}
	for (size_t i = 0; i < strings.size(); ++i)
		c.patch(entryTable + i * 8 + 4, static_cast<uint32_t>(c.cstr(strings[i])));

	AptBlob a;
	const char aHeader[] = "Apt Data:test\0\0\0";
	a.bytes.insert(a.bytes.end(), aHeader, aHeader + 16);

	const size_t rootActionCode = writePool(a, {0, 1, 2, 3});
	const uint8_t rootOps[] = {
		0xA2, 0, 0xA2, 1, 0x1D,
		0xA2, 2, 0xAE, 0, 0x1D,
		0xA2, 3, 0xAE, 0, 0x1D,
		0x00
	};
	a.bytes.insert(a.bytes.end(), std::begin(rootOps), std::end(rootOps));
	const size_t rootAction = a.u32(1);
	a.u32(static_cast<uint32_t>(rootActionCode));

	const size_t loadCode = writeSetRgbAction(a, {4, 5, 6, 7, 2, 8}, false);
	const size_t evTable = a.u32(1);
	a.u32(0);
	a.u32(static_cast<uint32_t>(loadCode));
	const size_t evList = a.u32(1);
	a.u32(static_cast<uint32_t>(evTable));

	const size_t placeLoad = writePlaceItem(a, 1, 1, "boxClip", static_cast<uint32_t>(evList));
	const size_t placeSprite = writePlaceItem(a, 2, 2, "frameSprite", 0);
	const size_t placePlain = writePlaceItem(a, 3, 1, "plainClip", 0);

	const size_t rootItems = a.u32(static_cast<uint32_t>(rootAction));
	a.u32(static_cast<uint32_t>(placeLoad));
	a.u32(static_cast<uint32_t>(placeSprite));
	a.u32(static_cast<uint32_t>(placePlain));
	const size_t rootFrameTable = a.u32(4);
	a.u32(static_cast<uint32_t>(rootItems));

	const size_t sprActionCode = writeSetRgbAction(a, {4, 5, 6, 7, 3, 8}, true);
	const size_t sprAction = a.u32(1);
	a.u32(static_cast<uint32_t>(sprActionCode));
	const size_t sprChild = writePlaceItem(a, 1, 1, "innerShape", 0);
	const size_t sprItems = a.u32(static_cast<uint32_t>(sprAction));
	a.u32(static_cast<uint32_t>(sprChild));
	const size_t sprFrameTable = a.u32(2);
	a.u32(static_cast<uint32_t>(sprItems));

	const size_t sprChar = a.u32(5);
	a.u32(0x09876543u);
	a.u32(1);
	a.u32(static_cast<uint32_t>(sprFrameTable));

	const size_t shapeChar = a.u32(1);
	a.u32(0x09876543u);

	const size_t rootOffset = a.u32(9);
	a.u32(0x09876543u);
	a.u32(1);
	a.u32(static_cast<uint32_t>(rootFrameTable));
	a.u32(0);
	a.u32(3);
	const size_t charTablePatch = a.u32(0);
	a.u32(1024);
	a.u32(768);
	a.u32(33);
	a.u32(0);
	a.u32(0);
	a.u32(0);
	a.u32(0);

	const size_t charTable = a.u32(static_cast<uint32_t>(rootOffset));
	a.u32(static_cast<uint32_t>(shapeChar));
	a.u32(static_cast<uint32_t>(sprChar));
	a.patch(charTablePatch, static_cast<uint32_t>(charTable));
	c.patch(rootPatch, static_cast<uint32_t>(rootOffset));

	auto rootTimeline = AptTimeline::read(a.bytes, c.bytes, 0);
	auto sprTimeline = AptTimeline::read(a.bytes, c.bytes, 2);
	ASSERT_TRUE(rootTimeline.has_value());
	ASSERT_TRUE(sprTimeline.has_value());

	AptPlayer player(*rootTimeline, [&](Int ch) -> const AptTimeline * {
		return ch == 2 ? &*sprTimeline : nullptr;
	});
	player.advance(33);

	const auto &list = player.displayList();
	auto findPath = [&](std::string_view path) -> const AptResolved * {
		for (const AptResolved &item : list)
			if (item.instancePath == path)
				return &item;
		return nullptr;
	};

	const AptResolved *box = findPath("boxClip");
	const AptResolved *inner = findPath("frameSprite/innerShape");
	const AptResolved *plain = findPath("plainClip");
	ASSERT_NE(box, nullptr);
	ASSERT_NE(inner, nullptr);
	ASSERT_NE(plain, nullptr);

	EXPECT_FLOAT_EQ(box->mul[0], 0.0f);
	EXPECT_FLOAT_EQ(box->mul[1], 0.0f);
	EXPECT_FLOAT_EQ(box->mul[2], 0.0f);
	EXPECT_EQ(static_cast<int>(std::lround(box->add[0] * 255.0f)), 116);
	EXPECT_EQ(static_cast<int>(std::lround(box->add[1] * 255.0f)), 128);
	EXPECT_EQ(static_cast<int>(std::lround(box->add[2] * 255.0f)), 142);

	EXPECT_FLOAT_EQ(inner->mul[0], 0.0f);
	EXPECT_FLOAT_EQ(inner->mul[1], 0.0f);
	EXPECT_FLOAT_EQ(inner->mul[2], 0.0f);
	EXPECT_EQ(static_cast<int>(std::lround(inner->add[0] * 255.0f)), 116);
	EXPECT_EQ(static_cast<int>(std::lround(inner->add[1] * 255.0f)), 128);
	EXPECT_EQ(static_cast<int>(std::lround(inner->add[2] * 255.0f)), 142);

	EXPECT_FLOAT_EQ(plain->mul[0], 1.0f);
	EXPECT_FLOAT_EQ(plain->mul[1], 1.0f);
	EXPECT_FLOAT_EQ(plain->mul[2], 1.0f);
	EXPECT_FLOAT_EQ(plain->add[0], 0.0f);
	EXPECT_FLOAT_EQ(plain->add[1], 0.0f);
	EXPECT_FLOAT_EQ(plain->add[2], 0.0f);
}
