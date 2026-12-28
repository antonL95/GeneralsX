#include <gtest/gtest.h>

#include "GameLogic/ScriptedObstacleRules.h"

namespace
{
using namespace ScriptedObstacleRules;

TEST(ScriptedObstacleRulesTest, OpensAPlainStructure)
{
	EXPECT_TRUE(staysOpenGround({.structure = true}));
}

TEST(ScriptedObstacleRulesTest, KeepsStructuresWithAGeometryUpgradeSolid)
{
	EXPECT_FALSE(staysOpenGround({.structure = true, .geometryUpgrade = true}));
}

TEST(ScriptedObstacleRulesTest, LeavesCratersWallsAndCastlePiecesAlone)
{
	EXPECT_FALSE(staysOpenGround({.structure = true, .gate = true}));
	EXPECT_FALSE(staysOpenGround({.structure = true, .blastCrater = true}));
	EXPECT_FALSE(staysOpenGround({.structure = true, .wall = true}));
	EXPECT_FALSE(staysOpenGround({.structure = true, .castlePiece = true}));
	EXPECT_FALSE(staysOpenGround({}));
}
}
