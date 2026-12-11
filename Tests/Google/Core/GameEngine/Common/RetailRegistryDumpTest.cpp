#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <gtest/gtest.h>

#include "Common/RetailRegistryDump.h"

namespace
{
typedef void (*FakeParse)(void*);

void parseInt(void*) {}
void parseReal(void*) {}
void parseBool(void*) {}
void parseSkip(void*) {}
void parseUnknown(void*) {}

struct FakeField
{
	const char* token;
	FakeParse parse;
	const void* userData;
	int offset;
};

struct FakeObject
{
	int count;
	float scale;
	bool flag;
	unsigned char pad;
	unsigned short extra;
	int skipped;
	unsigned char raw[4];
};

struct FakeMux
{
	int level;
	float ratio;
};

struct FakeComposite
{
	FakeObject object;
	unsigned char gap[0x20 - sizeof(FakeObject)];
	FakeMux mux;
};

std::string decodeInt(const unsigned char* field, const void*)
{
	int value;
	std::memcpy(&value, field, sizeof value);
	return std::to_string(value);
}

std::string decodeReal(const unsigned char* field, const void*)
{
	float value;
	std::memcpy(&value, field, sizeof value);
	char buffer[32];
	std::snprintf(buffer, sizeof buffer, "%g", static_cast<double>(value));
	return buffer;
}

std::string decodeBool(const unsigned char* field, const void*)
{
	return *field ? "1" : "0";
}

const RetailRegistryDump::ParserInfo kParsers[] = {
	{ reinterpret_cast<const void*>(&parseInt), "int", decodeInt, false },
	{ reinterpret_cast<const void*>(&parseReal), "real", decodeReal, false },
	{ reinterpret_cast<const void*>(&parseBool), "bool", decodeBool, false },
	{ reinterpret_cast<const void*>(&parseSkip), "int", nullptr, true },
};

const FakeField kObjectTable[] = {
	{ "Count", parseInt, nullptr, static_cast<int>(offsetof(FakeObject, count)) },
	{ "Scale", parseReal, nullptr, static_cast<int>(offsetof(FakeObject, scale)) },
	{ "Flag", parseBool, nullptr, static_cast<int>(offsetof(FakeObject, flag)) },
	{ "Ignored", parseSkip, nullptr, static_cast<int>(offsetof(FakeObject, skipped)) },
	{ "Blob", parseUnknown, nullptr, static_cast<int>(offsetof(FakeObject, raw)) },
	{ nullptr, nullptr, nullptr, 0 },
};

const FakeField kMuxTable[] = {
	{ "Level", parseInt, nullptr, static_cast<int>(offsetof(FakeMux, level)) },
	{ "Ratio", parseReal, nullptr, static_cast<int>(offsetof(FakeMux, ratio)) },
	{ "Count", parseInt, nullptr, 0 },
	{ nullptr, nullptr, nullptr, 0 },
};

std::string dumpToString(RetailRegistryDump::Writer& writer, std::FILE* file)
{
	std::fflush(file);
	std::rewind(file);
	std::string text;
	char buffer[256];
	while (std::fgets(buffer, sizeof buffer, file))
		text += buffer;
	(void)writer;
	return text;
}
}

TEST(RetailRegistryDump, WritesTypedRowsSkippedAndUnmappedFields)
{
	FakeObject object = {};
	object.count = 7;
	object.scale = 1.5f;
	object.flag = true;
	object.skipped = 99;
	object.raw[0] = 0xde;
	object.raw[1] = 0xad;
	object.raw[2] = 0xbe;
	object.raw[3] = 0xef;

	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = { { kObjectTable, 0 } };
	writer.dumpChain("Thing", "Sample", "", chain, &object, sizeof object);

	const std::string expected =
		"Thing\tSample\t\tCount\tint\t7\tours\t\t\n"
		"Thing\tSample\t\tScale\treal\t1.5\tours\t\t\n"
		"Thing\tSample\t\tFlag\tbool\t1\tours\t\t\n"
		"Thing\tSample\t\tIgnored\tint\t\tours\t\tskipped\n"
		"Thing\tSample\t\tBlob\tunmapped\tbytes=deadbeef\tours\t\t\n";
	EXPECT_EQ(dumpToString(writer, file), expected);
	EXPECT_EQ(writer.rows(), 5u);
	std::fclose(file);
}

TEST(RetailRegistryDump, ReadsMuxFieldsAtTheirBaseOffsetAndKeepsTheFirstOfADuplicateToken)
{
	FakeComposite composite = {};
	composite.object.count = 3;
	composite.mux.level = 4;
	composite.mux.ratio = 0.25f;

	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = {
		{ kObjectTable, 0 },
		{ kMuxTable, static_cast<unsigned>(offsetof(FakeComposite, mux)) },
	};
	writer.dumpChain("Thing", "Mux", "module:ModuleTag_01", chain, &composite, sizeof composite);

	const std::string text = dumpToString(writer, file);
	EXPECT_NE(text.find("Thing\tMux\tmodule:ModuleTag_01\tLevel\tint\t4\tours\t\t\n"), std::string::npos);
	EXPECT_NE(text.find("Thing\tMux\tmodule:ModuleTag_01\tRatio\treal\t0.25\tours\t\t\n"), std::string::npos);
	EXPECT_NE(text.find("Thing\tMux\tmodule:ModuleTag_01\tCount\tint\t3\tours\t\t\n"), std::string::npos);
	EXPECT_EQ(text.find("\tCount\tint\t0\t"), std::string::npos);
	std::fclose(file);
}

TEST(RetailRegistryDump, HeaderNamesEveryColumnOfTheRowFormat)
{
	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	writer.writeHeader();
	EXPECT_EQ(dumpToString(writer, file), "store\tentry\tpath\tfield\tkind\tvalue\tsource\tmap\tflags\n");
	EXPECT_EQ(writer.rows(), 0u);
	std::fclose(file);
}

TEST(RetailRegistryDump, TextWithTabsAndNewlinesCannotBreakTheRowFormat)
{
	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	writer.row("Thing", "A\tB", "", "Name", "astr", "x\ny", "");
	EXPECT_EQ(dumpToString(writer, file), "Thing\tA B\t\tName\tastr\tx y\tours\t\t\n");
	std::fclose(file);
}

namespace
{
void parseNugget(void*) {}

const FakeField kNuggetTable[] = {
	{ "Sound", parseNugget, nullptr, 0 },
	{ "Count", parseInt, nullptr, static_cast<int>(offsetof(FakeObject, count)) },
	{ "Blob", parseUnknown, nullptr, static_cast<int>(offsetof(FakeObject, raw)) },
	{ nullptr, nullptr, nullptr, 0 },
};

std::string flushToString(const RetailRegistryDump::CapturedBlocks& blocks)
{
	std::FILE* file = std::tmpfile();
	blocks.flush(file);
	std::fflush(file);
	std::rewind(file);
	std::string text;
	char buffer[256];
	while (std::fgets(buffer, sizeof buffer, file))
		text += buffer;
	std::fclose(file);
	return text;
}
}

TEST(RetailRegistryDump, CapturedBlockWritesOneRowPerTableField)
{
	FakeObject object = {};
	object.count = 2;
	object.raw[0] = 0x0a;
	RetailRegistryDump::CapturedBlocks blocks;
	blocks.begin("Armor", "Plate");
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = { { kNuggetTable, 0 } };
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &object, sizeof object);

	const std::string text = flushToString(blocks);
	EXPECT_NE(text.find("Armor\tPlate\t\tCount\tint\t2\tours\t\t\n"), std::string::npos);
	EXPECT_NE(text.find("Armor\tPlate\t\tSound\tunmapped\t"), std::string::npos);
	EXPECT_NE(text.find("Armor\tPlate\t\tBlob\tunmapped\tbytes=0a000000\t"), std::string::npos);
	EXPECT_EQ(blocks.rowCount(), 3u);
}

TEST(RetailRegistryDump, CapturedBlockDefinedTwiceKeepsOnlyTheLastDefinition)
{
	FakeObject first = {};
	first.count = 1;
	FakeObject second = {};
	second.count = 9;
	RetailRegistryDump::CapturedBlocks blocks;
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = { { kObjectTable, 0 } };
	blocks.begin("Rank", "R1");
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &first, sizeof first);
	blocks.begin("Rank", "R1");
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &second, sizeof second);

	const std::string text = flushToString(blocks);
	EXPECT_NE(text.find("Rank\tR1\t\tCount\tint\t9\t"), std::string::npos);
	EXPECT_EQ(text.find("Rank\tR1\t\tCount\tint\t1\t"), std::string::npos);
}

TEST(RetailRegistryDump, MissingStoresGetOneRowEachAndStoresWithRowsGetNone)
{
	RetailRegistryDump::CapturedBlocks blocks;
	FakeObject object = {};
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = { { kObjectTable, 0 } };
	blocks.begin("Armor", "Plate");
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &object, sizeof object);

	const std::vector<std::string> wanted = { "Armor", "BannerType" };
	std::FILE* file = std::tmpfile();
	blocks.flushMissing(file, wanted);
	std::fflush(file);
	std::rewind(file);
	char buffer[256];
	std::string text;
	while (std::fgets(buffer, sizeof buffer, file))
		text += buffer;
	std::fclose(file);
	EXPECT_EQ(text, "BannerType\t\t\t\tmissing\t\tours\t\tmissing\n");
}

TEST(RetailRegistryDump, AppendedBlockKeepsEveryDefinitionOfTheSameEntry)
{
	FakeObject first = {};
	first.count = 1;
	FakeObject second = {};
	second.count = 9;
	RetailRegistryDump::CapturedBlocks blocks;
	std::vector<RetailRegistryDump::TableAt<FakeField>> chain = { { kObjectTable, 0 } };
	blocks.begin("AIBase", "Dwarves", true);
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &first, sizeof first);
	blocks.begin("AIBase", "Dwarves", true);
	blocks.finish(kParsers, sizeof kParsers / sizeof kParsers[0], chain, &second, sizeof second);

	const std::string text = flushToString(blocks);
	EXPECT_NE(text.find("AIBase\tDwarves\t\tCount\tint\t9\t"), std::string::npos);
	EXPECT_NE(text.find("AIBase\tDwarves\t\tCount\tint\t1\t"), std::string::npos);
	EXPECT_EQ(blocks.rowCount(), 10u);
}

TEST(RetailRegistryDump, ScriptTemplateWritesTheFourNameRowsOfTheOriginal)
{
	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	writer.scriptTemplate("ScriptAction", "SET_FLAG", "Scripting/Flags", "", "No Help.");
	const std::string expected =
		"ScriptAction\tSET_FLAG\t\tInternalName\tastr\tSET_FLAG\tours\t\t\n"
		"ScriptAction\tSET_FLAG\t\tUIName\tastr\tScripting/Flags\tours\t\t\n"
		"ScriptAction\tSET_FLAG\t\tUIName2\tastr\t\tours\t\t\n"
		"ScriptAction\tSET_FLAG\t\tHelpText\tastr\tNo Help.\tours\t\t\n";
	EXPECT_EQ(dumpToString(writer, file), expected);
	EXPECT_EQ(writer.rows(), 4u);
	std::fclose(file);
}
