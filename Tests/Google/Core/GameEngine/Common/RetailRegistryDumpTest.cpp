#include <cstddef>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <gtest/gtest.h>

#include "Common/RetailRegistryDump.h"
#include <bitset>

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

RetailRegistryDump::DecodedField decodeInt(const unsigned char* field, const void*, const unsigned char*)
{
	int value;
	std::memcpy(&value, field, sizeof value);
	return { std::to_string(value) };
}

RetailRegistryDump::DecodedField decodeReal(const unsigned char* field, const void*, const unsigned char*)
{
	float value;
	std::memcpy(&value, field, sizeof value);
	char buffer[32];
	std::snprintf(buffer, sizeof buffer, "%g", static_cast<double>(value));
	return { buffer };
}

RetailRegistryDump::DecodedField decodeBool(const unsigned char* field, const void*, const unsigned char*)
{
	return { *field ? "1" : "0" };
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

TEST(RetailRegistryDump, WritesEnumNamesFromTheirOwnTablesAndFlagsUnknownValues)
{
	struct LookupEntry
	{
		const char* name;
		int value;
	};
	struct Values
	{
		int index = 1;
		unsigned char byteIndex = 128;
		int lookup = -7;
		int unknown = 50;
		int missingTable = 0;
	};
	const char* names[] = { "SECOND_IN_ORIGINAL", "FIRST_IN_ORIGINAL", nullptr };
	const char* byteNames[130] = {};
	for (int index = 0; index < 128; ++index)
		byteNames[index] = "LOW_INDEX";
	byteNames[128] = "HIGH_BYTE";
	const LookupEntry lookup[] = { { "ZERO", 0 }, { "NEGATIVE", -7 }, { "ALIAS", -7 }, { nullptr, 0 } };
	const RetailRegistryDump::ParserInfo parsers[] = {
		{ reinterpret_cast<const void*>(parseInt), "indexlist:user", RetailRegistryDump::decodeIndexList, false },
		{ reinterpret_cast<const void*>(parseBool), "indexlist8:user", RetailRegistryDump::decodeByteIndexList, false },
		{ reinterpret_cast<const void*>(parseReal), "enum:user", RetailRegistryDump::decodeLookupList<LookupEntry>, false },
	};
	const FakeField fields[] = {
		{ "Index", parseInt, names, offsetof(Values, index) },
		{ "ByteIndex", parseBool, byteNames, offsetof(Values, byteIndex) },
		{ "Lookup", parseReal, lookup, offsetof(Values, lookup) },
		{ "UnknownIndex", parseInt, names, offsetof(Values, unknown) },
		{ "UnknownLookup", parseReal, lookup, offsetof(Values, unknown) },
		{ "MissingTable", parseInt, nullptr, offsetof(Values, missingTable) },
		{ nullptr, nullptr, nullptr, 0 },
	};
	const Values values;
	std::string text;
	RetailRegistryDump::Writer writer(&text, parsers, std::size(parsers));
	writer.dumpChain("Thing", "Enums", "", std::vector<RetailRegistryDump::TableAt<FakeField>>{ { fields, 0 } }, &values, sizeof values);
	EXPECT_EQ(text,
		"Thing\tEnums\t\tIndex\tindexlist:user\tFIRST_IN_ORIGINAL\tours\t\t\n"
		"Thing\tEnums\t\tByteIndex\tindexlist8:user\tHIGH_BYTE\tours\t\t\n"
		"Thing\tEnums\t\tLookup\tenum:user\tNEGATIVE\tours\t\t\n"
		"Thing\tEnums\t\tUnknownIndex\tindexlist:user\t50\tours\t\tunresolved_enum\n"
		"Thing\tEnums\t\tUnknownLookup\tenum:user\t50\tours\t\tunresolved_enum\n"
		"Thing\tEnums\t\tMissingTable\tindexlist:user\t0\tours\t\tunresolved_enum\n");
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

TEST(RetailRegistryDump, LocomotorSetWritesTheNameAndSpeedRowsOfTheOriginal)
{
	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	writer.locomotorSet("Soldier", "", { "SET_NORMAL", "FootLocomotor", 45.5f });
	writer.locomotorSet("Soldier", "override:0", { "SET_PANIC", "RunLocomotor", 60.0f });
	const std::string expected =
		"Object\tSoldier\tlocomotor:SET_NORMAL\tLocomotor\tastr\tFootLocomotor\tours\t\t\n"
		"Object\tSoldier\tlocomotor:SET_NORMAL\tSpeed\treal\t45.5\tours\t\t\n"
		"Object\tSoldier\toverride:0:locomotor:SET_PANIC\tLocomotor\tastr\tRunLocomotor\tours\t\t\n"
		"Object\tSoldier\toverride:0:locomotor:SET_PANIC\tSpeed\treal\t60\tours\t\t\n";
	EXPECT_EQ(dumpToString(writer, file), expected);
	std::fclose(file);
}

TEST(RetailRegistryDump, ExperienceLevelJoinsListsAndOmitsEmptyUpgrades)
{
	std::FILE* file = std::tmpfile();
	ASSERT_NE(file, nullptr);
	RetailRegistryDump::Writer writer(file, kParsers, sizeof kParsers / sizeof kParsers[0]);
	RetailRegistryDump::ExperienceLevelValues level;
	level.name = "Level1";
	level.targetNames = { "A", "B" };
	level.tintColor[0] = 1.0f;
	level.decalOpacityMin = 0.8f;
	level.levelUpFx = "FX:Level";
	level.decalColor = 0xff0000ffu;
	writer.experienceLevel(level);
	const std::string text = dumpToString(writer, file);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\t\tTargetNames\tlist_of:astr\tA;B\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\t\tLevelUpOCL\tname_ref:ObjectCreationList\t<null>\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\t\tEmotionType\tenum:EmotionType\t-1\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\t\tLevelUpTintColor\tinline_struct:rgb_color\t1,0,0\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\tsub:SelectionDecal:0\tOpacityMin\tpercent\t0.8\t"), std::string::npos);
	EXPECT_EQ(text.find("\tUpgrades\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\t\tLevelUpFx\tfx_list\tFX:Level\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\tsub:SelectionDecal:0\tColor\traw32\t0xFF0000FF\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\tsub:SelectionDecal:0\tRotationsPerMinute\treal\t0\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\tsub:SelectionDecal:0\tSpiralAcceleration\treal\t0\t"), std::string::npos);
	EXPECT_NE(text.find("ExperienceLevel\tLevel1\tsub:SelectionDecal:0\tOnlyVisibleToOwningPlayer\tbool\t1\t"), std::string::npos);
	std::fclose(file);
}

TEST(RetailRegistryDump, WritesPrerequisitesOneLinePerEntryWithAlternativesAndSciences)
{
	const std::vector<RetailRegistryDump::PrerequisiteValues> prerequisites = {
		{ { "Barracks" }, { false }, {} },
		{ { "Forge", "Stable" }, { false, true }, {} },
		{ {}, {}, { "SCIENCE_A" } },
	};
	EXPECT_EQ("Object:Barracks;Object:Forge|Stable;Science:SCIENCE_A", RetailRegistryDump::prerequisiteText(prerequisites));
	EXPECT_EQ("", RetailRegistryDump::prerequisiteText({}));
}

TEST(RetailRegistryDump, ObjectReferenceWritesTheNameOrNull)
{
	EXPECT_EQ("OCL_Sample", RetailRegistryDump::nameOrNull("OCL_Sample"));
	EXPECT_EQ("<null>", RetailRegistryDump::nameOrNull(nullptr));
	EXPECT_EQ("<null>", RetailRegistryDump::nameOrNull(""));
}

TEST(RetailRegistryDump, SoundWritesTheEventNameOrNoSound)
{
	EXPECT_EQ("EVA:Sample", RetailRegistryDump::soundText("EVA:Sample"));
	EXPECT_EQ("NoSound", RetailRegistryDump::soundText(""));
	EXPECT_EQ("NoSound", RetailRegistryDump::soundText(nullptr));
}

TEST(RetailRegistryDump, AnimationWritesStateTimeAndTriggerAndNothingWhenUnset)
{
	EXPECT_EQ("AnimState:DEATH_2 AnimTime:5000 TriggerTime:0", RetailRegistryDump::animationText("DEATH_2", 5000, 0));
	EXPECT_EQ("", RetailRegistryDump::animationText(nullptr, 5000, 0));
}

TEST(RetailRegistryDump, FlagMaskWritesSetNamesInBitOrderAndAStarWhenAllAreSet)
{
	const char* const names[] = { "FIRST", "SECOND", "THIRD", nullptr };
	std::bitset<3> bits;
	EXPECT_EQ("", RetailRegistryDump::flagText(bits, names, 3));
	bits.set(2);
	bits.set(0);
	EXPECT_EQ("FIRST THIRD", RetailRegistryDump::flagText(bits, names, 3));
	bits.set(1);
	EXPECT_EQ("*", RetailRegistryDump::flagText(bits, names, 3));
}

TEST(RetailRegistryDump, ObjectFilterWritesRulesThenIncludedThenExcludedNames)
{
	const RetailRegistryDump::FilterValues filter = { { "NONE", "SAME_PLAYER" }, { "CASTLE_KEEP" }, { "HERO" } };
	EXPECT_EQ("NONE SAME_PLAYER +CASTLE_KEEP -HERO", RetailRegistryDump::filterText(filter));
}

TEST(RetailRegistryDump, RangeAndListTextUseTheOriginalSeparators)
{
	EXPECT_EQ("2..5", RetailRegistryDump::rangeText(2, 5));
	EXPECT_EQ("a;b", RetailRegistryDump::listText({ "a", "b" }, ';'));
}

TEST(RetailRegistryDump, RegisteredParserDecodesWithItsObjectAtHand)
{
	const void* const proc = reinterpret_cast<const void*>(parseReal);
	static const RetailRegistryDump::Registration registration(proc, "custom:test",
		[](const unsigned char*, const void*, const unsigned char* object) { return RetailRegistryDump::DecodedField{ object ? "has object" : "no object" }; });
	bool found = false;
	for (const RetailRegistryDump::ParserInfo& parser : RetailRegistryDump::registeredParsers())
		if (std::string(parser.kind) == "custom:test")
			found = parser.proc == proc;
	EXPECT_TRUE(found);
}

TEST(RetailRegistryDump, DeathBitsDropTheEngineOnlyTypeAndShiftTheLaterOnes)
{
	EXPECT_EQ(0b0101u, RetailRegistryDump::originalDeathBits(0b1011u, 2));
	EXPECT_EQ(~0u, RetailRegistryDump::originalDeathBits(~0u, 21));
}
