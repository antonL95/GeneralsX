#include <cstdlib>
#include <map>
#include <string>
#include <gtest/gtest.h>

#include "Common/INIMath.h"
#include "Common/INIPreprocessor.h"

namespace
{
class FakeFiles
{
public:
	void add(const std::string& path, const std::string& contents)
	{
		m_files[path] = contents;
	}

	INIPreprocessor::FileReader reader()
	{
		return [this](const std::string& path, std::string& contents) {
			std::map<std::string, std::string>::const_iterator it = m_files.find(path);
			if (it == m_files.end())
				return false;
			contents = it->second;
			return true;
		};
	}

private:
	std::map<std::string, std::string> m_files;
};

std::string run(INIPreprocessor& preprocessor, const std::string& text)
{
	return preprocessor.process("Data\\INI\\Test.ini", text);
}
}

TEST(INIPreprocessor, LeavesPlainTextUnchanged)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "Object Foo\n  Side = Men\nEnd\n"), "Object Foo\n  Side = Men\nEnd\n");
	EXPECT_TRUE(preprocessor.getWarnings().empty());
}

TEST(INIPreprocessor, DefineLinesBecomeBlankLines)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define DAMAGE 50\nDamage = DAMAGE\n"), "\nDamage = 50\n");
	EXPECT_EQ(preprocessor.getDefineCount(), 1u);
}

TEST(INIPreprocessor, SubstitutesWholeTokensOnly)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define ARCHER 7\nA = ARCHER ARCHERS XARCHER ARCHER\n"), "\nA = 7 ARCHERS XARCHER 7\n");
}

TEST(INIPreprocessor, ExpandsDefinesAfterLabels)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor,
		"#define LOW 800\n#define HIGH #ADD( LOW 200 )\n"
		"ClipReloadTime = mIn:LOW MaX:HIGH\n"
		"RespawnRules = Time:HIGH Count_2:LOW\n"
		"Other = X:LOW Max:MISSING Bad-Label:LOW http://LOW\n"
		"Caption = \"A Time:LOW literal\"\n"),
		"\n\nClipReloadTime = mIn:800 MaX:#ADD( 800 200 )\n"
		"RespawnRules = Time:#ADD( 800 200 ) Count_2:800\n"
		"Other = X:800 Max:MISSING Bad-Label:LOW http://LOW\n"
		"Caption = \"A Time:LOW literal\"\n");
}

TEST(INIPreprocessor, LeavesRangeLabelsAloneWhenDisabled)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(preprocessor.process("Data\\INI\\Test.ini", "#define LOW 800\nDelayBetweenShots = Min:LOW Max:900\n", false),
		"\nDelayBetweenShots = Min:LOW Max:900\n");
}

TEST(INIPreprocessor, NamesAreCaseSensitive)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define CRITICAL 13\nPriority = critical\n"), "\nPriority = critical\n");
}

TEST(INIPreprocessor, NumericFieldReadsADefineWrittenInAnotherCase)
{
	INIPreprocessor preprocessor(nullptr);
	const std::string text =
		"#define GLORFINDEL_LVL3_EXP_AWARD 40\n"
		"ExperienceLevel CampaignThranduilLevel3\n"
		"\tExperienceAward = Glorfindel_LVL3_EXP_AWARD\n"
		"End\n";
	const std::string out = run(preprocessor, text);
	EXPECT_NE(out.find("\tExperienceAward = Glorfindel_LVL3_EXP_AWARD\n"), std::string::npos);
	std::string value;
	ASSERT_TRUE(preprocessor.findDefineIgnoringCase("Glorfindel_LVL3_EXP_AWARD", value));
	EXPECT_EQ(value, "40");
	EXPECT_EQ(evaluateINIDefineValue<int>(value, [](const char* token) { return static_cast<int>(std::strtol(token, nullptr, 10)); }), 40);
}

TEST(INIPreprocessor, CaseInsensitiveLookupPrefersTheExactName)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define ABC 1\n#define Abc 2\n");
	std::string value;
	ASSERT_TRUE(preprocessor.findDefineIgnoringCase("Abc", value));
	EXPECT_EQ(value, "2");
	ASSERT_TRUE(preprocessor.findDefineIgnoringCase("aBC", value));
	EXPECT_EQ(value, "1");
}

TEST(INIPreprocessor, CaseInsensitiveLookupExpandsNestedDefines)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define BASE_AWARD 30\n#define LEVEL_AWARD #ADD( BASE_AWARD 10 )\n");
	std::string value;
	ASSERT_TRUE(preprocessor.findDefineIgnoringCase("Level_Award", value));
	EXPECT_EQ(value, "#ADD( 30 10 )");
}

TEST(INIPreprocessor, CaseInsensitiveLookupMissesUnknownNames)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define LEVEL_AWARD 40\n");
	std::string value = "unchanged";
	EXPECT_FALSE(preprocessor.findDefineIgnoringCase("Level_Awards", value));
	EXPECT_EQ(value, "unchanged");
}

TEST(INIPreprocessor, LowercaseNamesWarn)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define Mixed 1\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_NE(preprocessor.getWarnings()[0].find("not uppercase"), std::string::npos);
}

TEST(INIPreprocessor, MultiTokenDefinesExpandToAllTokens)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define FILTER ANY  +Farm\t+Forge\nObjectFilter = FILTER\n"), "\nObjectFilter = ANY +Farm +Forge\n");
}

TEST(INIPreprocessor, AllDefinesOfAFileAreKnownBeforeItsFirstLine)
{
	INIPreprocessor preprocessor(nullptr);
	const std::string text =
		"Value = AWARD\n"
		"#define AWARD #ADD( TARGET 0 )\n"
		"#define TARGET 25\n";
	EXPECT_EQ(run(preprocessor, text), "Value = #ADD( 25 0 )\n\n\n");
	EXPECT_TRUE(preprocessor.getWarnings().empty());
}

TEST(INIPreprocessor, LeavesMathFunctionsForTheTypedScanners)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define BASE 100\nDamage = #MULTIPLY( BASE 1.5 )\n"), "\nDamage = #MULTIPLY( 100 1.5 )\n");
}

TEST(INIPreprocessor, DefinesPersistAcrossFiles)
{
	INIPreprocessor preprocessor(nullptr);
	preprocessor.process("Data\\INI\\GameData.ini", "#define HEAL 30\n");
	EXPECT_EQ(preprocessor.process("Data\\INI\\Object\\Hero.ini", "Amount = HEAL\n"), "Amount = 30\n");
	preprocessor.clearDefines();
	EXPECT_EQ(preprocessor.process("Data\\INI\\Object\\Hero.ini", "Amount = HEAL\n"), "Amount = HEAL\n");
}

TEST(INIPreprocessor, DuplicateDefinesWarnAndTheLastOneWins)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define A 1\n#define A 2\nV = A\n"), "\n\nV = 2\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_NE(preprocessor.getWarnings()[0].find("more than once"), std::string::npos);
}

TEST(INIPreprocessor, RepeatingADefineWithTheSameValueIsSilent)
{
	INIPreprocessor preprocessor(nullptr);
	preprocessor.process("Data\\INI\\GameData.ini", "#define BONUS 10\n");
	EXPECT_EQ(preprocessor.process("Data\\INI\\GameData.ini", "#define BONUS 10\nV = BONUS\n"), "\nV = 10\n");
	EXPECT_TRUE(preprocessor.getWarnings().empty());
}

TEST(INIPreprocessor, DefineWithoutValueWarns)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define EMPTY\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_EQ(preprocessor.getDefineCount(), 0u);
}

TEST(INIPreprocessor, LeavesOtherHashTokensAlone)
{
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "Animation = #(MODEL)_WLK\n"), "Animation = #(MODEL)_WLK\n");
}

TEST(INIPreprocessor, StripsBothCommentStyles)
{
	EXPECT_EQ(INIPreprocessor::stripComment("A = 1 ; note"), "A = 1 ");
	EXPECT_EQ(INIPreprocessor::stripComment("A = 1500// 1467"), "A = 1500");
	EXPECT_EQ(INIPreprocessor::stripComment("A = 1 // x ; y"), "A = 1 ");
	EXPECT_EQ(INIPreprocessor::stripComment("URL = http://www.ea.com // home"), "URL = http://www.ea.com ");
	EXPECT_EQ(INIPreprocessor::stripComment("URL = file:///c:\\dev"), "URL = file:///c:\\dev");
	INIPreprocessor preprocessor(nullptr);
	EXPECT_EQ(run(preprocessor, "#define D 350 // was 400\nV = D\n"), "\nV = 350\n");
}

TEST(INIPreprocessor, ResolvesIncludePaths)
{
	EXPECT_EQ(INIPreprocessor::resolveIncludePath("Data\\INI\\Weapon.ini", "Includes\\Damage.inc"), "Data\\INI\\Includes\\Damage.inc");
	EXPECT_EQ(INIPreprocessor::resolveIncludePath("Data\\INI\\CommandButton.ini", "\\includes\\highpass.inc"), "Data\\INI\\includes\\highpass.inc");
	EXPECT_EQ(INIPreprocessor::resolveIncludePath("Data\\INI\\Campaigns\\Scenarios\\A.inc", "..\\Common\\B.inc"), "Data\\INI\\Campaigns\\Common\\B.inc");
	EXPECT_EQ(INIPreprocessor::resolveIncludePath("Data/INI/Object/Hero.ini", "./Hero.inc"), "Data\\INI\\Object\\Hero.inc");
}

TEST(INIPreprocessor, InlinesIncludedFiles)
{
	FakeFiles files;
	files.add("Data\\INI\\Includes\\Defines.inc", "#define HP 400\n");
	files.add("Data\\INI\\Includes\\Body.inc", "  MaxHealth = HP\n");
	INIPreprocessor preprocessor(files.reader());
	const std::string text =
		"#include \"Includes\\Defines.inc\"\n"
		"Object Foo\n"
		"#include \"Includes\\Body.inc\"\n"
		"End\n";
	EXPECT_EQ(run(preprocessor, text), "\n\nObject Foo\n\n  MaxHealth = 400\nEnd\n");
	EXPECT_TRUE(preprocessor.getWarnings().empty());
}

TEST(INIPreprocessor, DefinesFromIncludesAreKnownBeforeTheIncludeLine)
{
	FakeFiles files;
	files.add("Data\\INI\\Late.inc", "#define LATE 9\n");
	INIPreprocessor preprocessor(files.reader());
	EXPECT_EQ(run(preprocessor, "V = LATE\n#include \"Late.inc\"\n"), "V = 9\n\n\n");
}

TEST(INIPreprocessor, IncludesResolveRelativeToTheIncludingFile)
{
	FakeFiles files;
	files.add("Data\\INI\\A\\Outer.inc", "#include \"Inner.inc\"\n");
	files.add("Data\\INI\\A\\Inner.inc", "X = 1\n");
	INIPreprocessor preprocessor(files.reader());
	EXPECT_EQ(run(preprocessor, "#include \"A\\Outer.inc\"\n"), "\n\nX = 1\n");
}

TEST(INIPreprocessor, MissingIncludeWarns)
{
	FakeFiles files;
	INIPreprocessor preprocessor(files.reader());
	EXPECT_EQ(run(preprocessor, "#include \"Nope.inc\"\nX = 1\n"), "\nX = 1\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_NE(preprocessor.getWarnings()[0].find("Data\\INI\\Nope.inc"), std::string::npos);
}

TEST(INIPreprocessor, RecursiveIncludeStopsAtDepthLimit)
{
	FakeFiles files;
	files.add("Data\\INI\\Self.inc", "#include \"Self.inc\"\n");
	INIPreprocessor preprocessor(files.reader());
	run(preprocessor, "#include \"Self.inc\"\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_NE(preprocessor.getWarnings()[0].find("nested too deeply"), std::string::npos);
}

TEST(INIPreprocessor, RecursiveDefineStopsAtDepthLimit)
{
	INIPreprocessor preprocessor(nullptr);
	run(preprocessor, "#define LOOP LOOP\nV = LOOP\n");
	ASSERT_EQ(preprocessor.getWarnings().size(), 1u);
	EXPECT_NE(preprocessor.getWarnings()[0].find("nested too deeply"), std::string::npos);
}
