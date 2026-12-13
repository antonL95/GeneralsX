#include "GameClient/AptTimeline.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	struct Blob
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
			uint32_t bits;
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

		void op(uint8_t code, bool aligned = false)
		{
			bytes.push_back(code);
			if (aligned)
				while (bytes.size() % 4)
					bytes.push_back(0);
		}
	};

	struct Movie
	{
		std::vector<uint8_t> apt;
		std::vector<uint8_t> constants;
	};

	size_t stopCode(Blob &b)
	{
		b.align();
		const size_t at = b.bytes.size();
		b.op(0x07);
		b.op(0x00);
		return at;
	}

	size_t gotoPlayParentCode(Blob &b)
	{
		const size_t label = b.cstr("_up");
		const size_t parent = b.cstr("_parent");
		const size_t method = b.cstr("gotoAndPlay");
		b.align();
		const size_t at = b.bytes.size();
		b.op(0xA1, true);
		b.u32(uint32_t(label));
		b.op(0x5A);
		b.op(0xA4, true);
		b.u32(uint32_t(parent));
		b.op(0xA1, true);
		b.u32(uint32_t(method));
		b.op(0x5D);
		b.op(0x00);
		return at;
	}

	size_t setMemberCode(Blob &b)
	{
		b.align();
		const size_t at = b.bytes.size();
		b.op(0x4F);
		b.op(0x00);
		return at;
	}

	size_t actionItem(Blob &b, size_t code)
	{
		const size_t at = b.u32(1);
		b.u32(uint32_t(code));
		return at;
	}

	size_t labelItem(Blob &b, const std::string &name, uint32_t frame)
	{
		const size_t text = b.cstr(name);
		const size_t at = b.u32(2);
		b.u32(uint32_t(text));
		b.u32(0);
		b.u32(frame);
		return at;
	}

	size_t placeItem(Blob &b, int depth, int character, float tx, const std::string &name)
	{
		const size_t text = b.cstr(name);
		const size_t at = b.u32(3);
		b.u32(2 | 4 | 8 | 32);
		b.u32(uint32_t(depth));
		b.u32(uint32_t(character));
		b.f32(2);
		b.f32(0);
		b.f32(0);
		b.f32(2);
		b.f32(tx);
		b.f32(0);
		b.u32(0x80FF00FFu);
		b.u32(0x00000000u);
		b.f32(0);
		b.u32(uint32_t(text));
		b.u32(0);
		b.u32(0);
		return at;
	}

	struct Scenario
	{
		Movie movie;
	};

	Scenario scenarioWithFrames(int frameCount, int labelFrame, const std::string &label, int actionFrame, size_t (*code)(Blob &), bool useAction)
	{
		Blob b;
		const char header[] = "Apt Data:7\x1a";
		b.bytes.assign(header, header + sizeof(header) - 1);
		b.bytes.push_back(0);
		b.bytes.push_back(0);
		std::vector<std::vector<size_t>> frames(static_cast<size_t>(frameCount));
		for (int f = 0; f < frameCount; ++f)
		{
			if (f == labelFrame)
				frames[size_t(f)].push_back(labelItem(b, label, uint32_t(f)));
			if (f == 0)
				frames[size_t(f)].push_back(placeItem(b, 3, 1, 10.0f, "btn"));
			if (useAction && f == actionFrame)
				frames[size_t(f)].push_back(actionItem(b, code(b)));
		}
		std::vector<std::pair<size_t, size_t>> records;
		for (const auto &items : frames)
		{
			const size_t table = b.align();
			for (size_t item : items)
				b.u32(uint32_t(item));
			records.emplace_back(items.size(), table);
		}
		const size_t frameTable = b.align();
		for (const auto &record : records)
		{
			b.u32(uint32_t(record.first));
			b.u32(uint32_t(record.second));
		}
		const size_t root = b.align();
		b.u32(9);
		b.u32(0x09876543);
		b.u32(uint32_t(frames.size()));
		b.u32(uint32_t(frameTable));
		b.u32(0);
		b.u32(1);
		const size_t charTable = b.u32(0);
		b.u32(1024);
		b.u32(768);
		b.u32(40);
		b.u32(0);
		b.u32(0);
		b.u32(0);
		b.u32(0);
		b.patch(root + 8 + 16, uint32_t(charTable));
		b.patch(charTable, uint32_t(root));
		Scenario scenario;
		scenario.movie.apt = b.bytes;
		Blob c;
		const char magic[] = "Apt constant file\x1a";
		c.bytes.assign(magic, magic + sizeof(magic) - 1);
		c.bytes.push_back(0);
		c.bytes.push_back(0);
		c.u32(uint32_t(root));
		c.u32(0);
		c.u32(32);
		scenario.movie.constants = c.bytes;
		return scenario;
	}

	AptAction onlyAction(const Scenario &scenario, int frame)
	{
		const auto timeline = AptTimeline::read(scenario.movie.apt, scenario.movie.constants, 0);
		EXPECT_TRUE(timeline.has_value());
		const AptFrame &f = timeline->frame(frame);
		EXPECT_EQ(f.actions.size(), 1u);
		return f.actions.front();
	}
}

TEST(AptTimeline, ReadsLabelsAndFrames)
{
	const Scenario scenario = scenarioWithFrames(6, 3, "_over", 0, stopCode, false);
	const auto timeline = AptTimeline::read(scenario.movie.apt, scenario.movie.constants, 0);
	ASSERT_TRUE(timeline.has_value());
	EXPECT_EQ(timeline->frameCount(), 6);
	ASSERT_TRUE(timeline->labelFrame("_over").has_value());
	EXPECT_EQ(*timeline->labelFrame("_over"), 3);
	EXPECT_EQ(timeline->frameTimeMs(), 40u);
	const AptPlace &place = timeline->frame(0).places.at(0);
	EXPECT_EQ(place.depth, 3);
	EXPECT_EQ(place.character, 1);
	EXPECT_EQ(place.instance, "btn");
	EXPECT_FLOAT_EQ(place.matrix[0], 2.0f);
	EXPECT_FLOAT_EQ(place.translate[0], 10.0f);
	EXPECT_NEAR(place.mul[3], 128.0f / 255.0f, 1e-6);
	EXPECT_FLOAT_EQ(place.mul[0], 1.0f);
}

TEST(AptTimeline, ClassifiesStop)
{
	const Scenario scenario = scenarioWithFrames(3, 0, "_a", 2, stopCode, true);
	EXPECT_EQ(onlyAction(scenario, 2).kind, AptAction::Kind::Stop);
}

TEST(AptTimeline, ClassifiesGotoPlayOnParent)
{
	const Scenario scenario = scenarioWithFrames(3, 0, "_a", 1, gotoPlayParentCode, true);
	const AptAction action = onlyAction(scenario, 1);
	EXPECT_EQ(action.kind, AptAction::Kind::GotoPlay);
	EXPECT_EQ(action.target, "_parent");
	EXPECT_EQ(action.label, "_up");
}

TEST(AptTimeline, UnknownOpcodeIsScripted)
{
	const Scenario scenario = scenarioWithFrames(3, 0, "_a", 1, setMemberCode, true);
	EXPECT_EQ(onlyAction(scenario, 1).kind, AptAction::Kind::Scripted);
}

TEST(AptTimeline, MissingLabelIsNoOp)
{
	const Scenario scenario = scenarioWithFrames(6, 3, "_over", 0, stopCode, false);
	const auto timeline = AptTimeline::read(scenario.movie.apt, scenario.movie.constants, 0);
	ASSERT_TRUE(timeline.has_value());
	EXPECT_FALSE(timeline->labelFrame("_nope").has_value());
}

TEST(AptTimeline, RejectsBadSignature)
{
	Scenario scenario = scenarioWithFrames(3, 0, "_a", 0, stopCode, false);
	const std::vector<uint8_t> garbage = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33};
	EXPECT_FALSE(AptTimeline::read(garbage, scenario.movie.constants, 0).has_value());
	EXPECT_FALSE(AptTimeline::read(scenario.movie.apt, garbage, 0).has_value());
	for (size_t i = 0; i < scenario.movie.apt.size(); ++i)
		if (scenario.movie.apt[i] == 0x43 && i + 3 < scenario.movie.apt.size() && scenario.movie.apt[i + 1] == 0x65 && scenario.movie.apt[i + 2] == 0x87 && scenario.movie.apt[i + 3] == 0x09)
			scenario.movie.apt[i] = 0;
	EXPECT_FALSE(AptTimeline::read(scenario.movie.apt, scenario.movie.constants, 0).has_value());
}
