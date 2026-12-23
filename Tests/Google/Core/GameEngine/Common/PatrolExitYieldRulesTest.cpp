#include <gtest/gtest.h>

#include "GameLogic/PatrolExitYieldRules.h"

namespace
{
using namespace PatrolExitYieldRules;

TEST(PatrolExitYieldRulesTest, DropsExitOnlyForSpawnedSingleSiblingOnExitPath)
{
	EXPECT_TRUE(shouldDropProductionExitOnYield(true, 93, 93, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(false, 93, 93, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 0, 0, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 94, true, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, false, false, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, true, true, false));
	EXPECT_FALSE(shouldDropProductionExitOnYield(true, 93, 93, true, false, true));
}

TEST(PatrolExitYieldRulesTest, CompletesYieldByDroppingExitOnceOrResumingMove)
{
	EXPECT_EQ(afterYieldCompletion(true, true, true, false), YieldCompletion::DropExitToIdle);
	EXPECT_EQ(afterYieldCompletion(true, false, true, false), YieldCompletion::ResumePrimary);
	EXPECT_EQ(afterYieldCompletion(true, false, false, true), YieldCompletion::ResumeMoveTo);
	EXPECT_EQ(afterYieldCompletion(false, true, true, false), YieldCompletion::ResumePrimary);
	EXPECT_EQ(afterYieldCompletion(true, true, false, true), YieldCompletion::ResumeMoveTo);
}
}
