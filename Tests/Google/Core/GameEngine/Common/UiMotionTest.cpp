#include "GameClient/UiMotion.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>

namespace
{
	const char *const kTable = R"(UiMotion Palantir
  Element = palantir:PalantirButtons/Buttons/Objectives/ButtonClip Event = Enter Label = _over
  Element = palantir:PalantirButtons/Buttons/Objectives/ButtonClip Event = Leave Label = _rollOut
  Element = ingamespellbook:Spell# Event = State Label = _active
  Handler = ingamespellbook:Spell#/HighlightOverlay:42 Name = DecrementLoopCounter Args = count _loop _stop
End
)";

	class UiMotionTableTest : public ::testing::Test
	{
	protected:
		void SetUp() override { UiMotion::instance().clear(); }
		void TearDown() override { UiMotion::instance().clear(); }
	};
}

TEST_F(UiMotionTableTest, ParsesTrigger)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse(kTable, error)) << error;
	const UiMotionTrigger *trigger = UiMotion::find("Palantir", "palantir:PalantirButtons/Buttons/Objectives/ButtonClip", UiMotionEvent::Enter);
	ASSERT_NE(trigger, nullptr);
	EXPECT_EQ(trigger->label, "_over");
	EXPECT_EQ(UiMotion::find("Palantir", "palantir:PalantirButtons/Buttons/Objectives/ButtonClip", UiMotionEvent::Leave)->label, "_rollOut");
	EXPECT_EQ(UiMotion::find("Palantir", "palantir:PalantirButtons/Buttons/Objectives/ButtonClip", UiMotionEvent::Press), nullptr);
	EXPECT_EQ(UiMotion::find("Other", "palantir:PalantirButtons/Buttons/Objectives/ButtonClip", UiMotionEvent::Enter), nullptr);
}

TEST_F(UiMotionTableTest, UnknownEventRejected)
{
	std::string error;
	EXPECT_FALSE(UiMotion::instance().parse("UiMotion A\n  Element = m:p Event = Wiggle Label = _x\nEnd\n", error));
	EXPECT_NE(error.find("unknown event"), std::string::npos);
	EXPECT_EQ(UiMotion::instance().triggerCount(), 0u);
}

TEST_F(UiMotionTableTest, DigitWildcardMatchesNumberedSiblings)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse(kTable, error)) << error;
	EXPECT_NE(UiMotion::find("Palantir", "ingamespellbook:Spell12", UiMotionEvent::State), nullptr);
	EXPECT_EQ(UiMotion::find("Palantir", "ingamespellbook:Spell", UiMotionEvent::State), nullptr);
	EXPECT_EQ(UiMotion::find("Palantir", "ingamespellbook:SpellX", UiMotionEvent::State), nullptr);
}

TEST_F(UiMotionTableTest, ParsesHandlerBinding)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse(kTable, error)) << error;
	const UiMotionBinding *binding = UiMotion::findBinding("ingamespellbook", "Spell3/HighlightOverlay", 42);
	ASSERT_NE(binding, nullptr);
	EXPECT_EQ(binding->handler, "DecrementLoopCounter");
	ASSERT_EQ(binding->args.size(), 3u);
	EXPECT_EQ(binding->args[2], "_stop");
	EXPECT_EQ(UiMotion::findBinding("ingamespellbook", "Spell3/HighlightOverlay", 41), nullptr);
}

TEST_F(UiMotionTableTest, LaterRowsOverrideEarlierOnes)
{
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse(kTable, error)) << error;
	ASSERT_TRUE(UiMotion::instance().parse("UiMotion Palantir\n  Element = palantir:PalantirButtons/Buttons/Objectives/ButtonClip Event = Enter Label = _hover\nEnd\n", error)) << error;
	EXPECT_EQ(UiMotion::find("Palantir", "palantir:PalantirButtons/Buttons/Objectives/ButtonClip", UiMotionEvent::Enter)->label, "_hover");
}

TEST_F(UiMotionTableTest, MalformedInputIsRejectedWithoutPartialLoad)
{
	std::string error;
	EXPECT_FALSE(UiMotion::instance().parse("UiMotion A\n  Element = m:p Event = Enter Label = _x\n", error));
	EXPECT_EQ(UiMotion::instance().triggerCount(), 0u);
	EXPECT_FALSE(UiMotion::instance().parse("Element = m:p Event = Enter Label = _x\n", error));
	EXPECT_FALSE(UiMotion::instance().parse("UiMotion A\n  Element = nocolon Event = Enter Label = _x\nEnd\n", error));
}

TEST_F(UiMotionTableTest, ShippedTableParses)
{
	const char *path = std::getenv("GENERALSX_UIMOTION_INI");
	if (!path)
		GTEST_SKIP();
	std::ifstream stream(path);
	ASSERT_TRUE(stream.good());
	std::stringstream text;
	text << stream.rdbuf();
	std::string error;
	ASSERT_TRUE(UiMotion::instance().parse(text.str(), error)) << error;
	EXPECT_GT(UiMotion::instance().triggerCount(), 100u);
	EXPECT_GT(UiMotion::instance().bindingCount(), 40u);
}
