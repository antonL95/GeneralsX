#include <cmath>
#include <gtest/gtest.h>

#include "GameLogic/BuildingReachRules.h"

namespace
{
float testSqrt(float v) { return std::sqrt(v); }

constexpr BuildingReachRules::MathOps kTestMath{ &testSqrt };
}

TEST(BuildingReachRulesTest, FinishBlowOnlyUntilFiringDurationExpires)
{
	using BuildingReachRules::finishingBlow;
	EXPECT_TRUE(finishingBlow(41, 41, 5, false));
	EXPECT_TRUE(finishingBlow(45, 41, 5, false));
	EXPECT_FALSE(finishingBlow(46, 41, 5, false));
	EXPECT_FALSE(finishingBlow(41, 41, 0, false));
	EXPECT_FALSE(finishingBlow(41, 41, 5, true));
	EXPECT_FALSE(finishingBlow(2, 0, 5, false));
}

TEST(BuildingReachRulesTest, GuardUsesOneDrawOnRestAndNoDrawAfterAttack)
{
	using BuildingReachRules::firstGuardScan;
	unsigned draws = 0;
	auto draw = [&](unsigned rate) { EXPECT_EQ(3u, rate); return draws++; };
	EXPECT_EQ(11u, firstGuardScan(10, 3, false, draw));
	EXPECT_EQ(11u, firstGuardScan(10, 3, false, draw));
	EXPECT_EQ(12u, firstGuardScan(10, 3, false, draw));
	EXPECT_EQ(13u, firstGuardScan(10, 3, false, draw));
	EXPECT_EQ(11u, firstGuardScan(10, 3, true, draw));
	EXPECT_EQ(4u, draws);
	EXPECT_EQ(16u, BuildingReachRules::nextGuardScan(13, 3));
	EXPECT_EQ(18u, BuildingReachRules::nextGuardScan(13, 5));
}

TEST(BuildingReachRulesTest, OnlyRestingAnchorDrawsTheGuardPhase)
{
	using BuildingReachRules::startsGuardScan;
	EXPECT_TRUE(startsGuardScan(true, false, false));
	EXPECT_FALSE(startsGuardScan(true, true, false));
	EXPECT_FALSE(startsGuardScan(true, false, true));
	EXPECT_FALSE(startsGuardScan(false, false, false));
}

TEST(BuildingReachRulesTest, KillingShotHoldsTheAttackOnTheFireUpdate)
{
	using BuildingReachRules::holdAfterShot;
	EXPECT_TRUE(holdAfterShot(21, 21, 4, false, true));
	EXPECT_FALSE(holdAfterShot(21, 21, 4, false, false));
	EXPECT_FALSE(holdAfterShot(21, 21, 4, true, true));
	EXPECT_FALSE(holdAfterShot(21, 21, 0, false, true));
}

TEST(BuildingReachRulesTest, SingleUnoffsetCylinderMatchesRadialSubtraction)
{
	const BuildingReachRules::PartSpec tower{
		BuildingReachRules::ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 30.0f, 30.0f, 150.0f, 1.0f, 0.0f
	};
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(-45.0f, 0.0f, 8.0f, &tower, 1u, kTestMath), 7.0f, 1e-4f);
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(-75.0f, 0.0f, 17.6f, &tower, 1u, kTestMath), 27.4f, 1e-4f);
	EXPECT_FLOAT_EQ(BuildingReachRules::nearestSurfaceDistance2D(-35.0f, 0.0f, 8.0f, &tower, 1u, kTestMath), 0.0f);
}

TEST(BuildingReachRulesTest, OrientedOffsetBoxUsesExactFaceDistanceAlongBothAxesAndRotation)
{
	const BuildingReachRules::PartSpec unrotatedBox{
		BuildingReachRules::ShapeKind::Box, 0.0f, -6.8f, 0.0f, 48.0f, 35.0f, 73.0f, 1.0f, 0.0f
	};
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(60.5f, 0.0f, 0.0f, &unrotatedBox, 1u, kTestMath), 12.5f, 1e-4f);
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(0.0f, 40.5f, 0.0f, &unrotatedBox, 1u, kTestMath), 12.3f, 1e-4f);

	const BuildingReachRules::PartSpec rotated90Box{
		BuildingReachRules::ShapeKind::Box, 6.8f, 0.0f, 0.0f, 48.0f, 35.0f, 73.0f, 0.0f, 1.0f
	};
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(0.0f, 60.5f, 0.0f, &rotated90Box, 1u, kTestMath), 12.5f, 1e-4f);
	EXPECT_NEAR(BuildingReachRules::nearestSurfaceDistance2D(-40.5f, 0.0f, 0.0f, &rotated90Box, 1u, kTestMath), 12.3f, 1e-4f);
}

TEST(BuildingReachRulesTest, MultiShapeGondorBarracksUsesNearestAdditionalBoxFace)
{
	const BuildingReachRules::PartSpec parts[] = {
		{ BuildingReachRules::ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 10.0f, 1.0f, 0.0f },
		{ BuildingReachRules::ShapeKind::Box, 6.27f, -14.2f, 0.0f, 38.7f, 58.0f, 68.0f, 1.0f, 0.0f },
		{ BuildingReachRules::ShapeKind::Box, -23.3f, 37.6f, 0.0f, 12.25f, 12.25f, 104.0f, 1.0f, 0.0f },
	};
	const float boromirDist = BuildingReachRules::nearestSurfaceDistance2D(-45.0f, 0.0f, 8.0f, parts, 3u, kTestMath);
	EXPECT_NEAR(boromirDist, 4.57f, 1e-2f);
	EXPECT_LE(boromirDist, 11.5f);
}

TEST(BuildingReachRulesTest, MultiShapeMordorOrcPitUsesAdditionalCylinder)
{
	const BuildingReachRules::PartSpec parts[] = {
		{ BuildingReachRules::ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 10.0f, 1.0f, 0.0f },
		{ BuildingReachRules::ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 58.0f, 58.0f, 36.0f, 1.0f, 0.0f },
	};
	const float dist = BuildingReachRules::nearestSurfaceDistance2D(-70.0f, 0.0f, 8.0f, parts, 2u, kTestMath);
	EXPECT_NEAR(dist, 4.0f, 1e-4f);
	EXPECT_LE(dist, 11.5f);
}

TEST(BuildingReachRulesTest, DirectionalTargetRadiusMatchesActiveWallAlongApproach)
{
	const BuildingReachRules::PartSpec barracks[] = {
		{ BuildingReachRules::ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 10.0f, 1.0f, 0.0f },
		{ BuildingReachRules::ShapeKind::Box, 6.27f, -14.2f, 0.0f, 38.7f, 58.0f, 68.0f, 1.0f, 0.0f },
	};
	EXPECT_NEAR(BuildingReachRules::directionalTargetRadius2D(-75.0f, 0.0f, 0.0f, 0.0f, barracks, 2u, kTestMath), 32.43f, 1e-2f);

	const BuildingReachRules::PartSpec box{
		BuildingReachRules::ShapeKind::Box, 0.0f, -6.8f, 0.0f, 48.0f, 35.0f, 73.0f, 1.0f, 0.0f
	};
	EXPECT_NEAR(BuildingReachRules::directionalTargetRadius2D(80.0f, 0.0f, 0.0f, 0.0f, &box, 1u, kTestMath), 48.0f, 1e-4f);
	EXPECT_NEAR(BuildingReachRules::directionalTargetRadius2D(0.0f, 60.0f, 0.0f, 0.0f, &box, 1u, kTestMath), 28.2f, 1e-4f);
}

TEST(BuildingReachRulesTest, MeleeWeaponsSkipStructureCollisionGateAndCenterApproach)
{
	EXPECT_FALSE(BuildingReachRules::usesStructureCollisionGate(true, true, true));
	EXPECT_TRUE(BuildingReachRules::usesStructureCollisionGate(true, false, true));
	EXPECT_FALSE(BuildingReachRules::usesStructureCollisionGate(true, false, false));

	EXPECT_FALSE(BuildingReachRules::usesCenterApproach(true, true, true));
	EXPECT_TRUE(BuildingReachRules::usesCenterApproach(true, true, false));
	EXPECT_TRUE(BuildingReachRules::usesCenterApproach(true, false, true));

	EXPECT_TRUE(BuildingReachRules::usesSelfOriginSplash(true, true));
	EXPECT_FALSE(BuildingReachRules::usesSelfOriginSplash(true, false));
	EXPECT_FALSE(BuildingReachRules::usesSelfOriginSplash(false, true));
}

TEST(BuildingReachRulesTest, ARingAroundTheStrikerReachesAStructureByItsShapeAndHisCircle)
{
	using namespace BuildingReachRules;
	const auto necromancerAt = [](float x, float y) { return Striker{x, y, 16.0f, 11.0f}; };
	const PartSpec tower{ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 30.0f, 30.0f, 150.0f, 1.0f, 0.0f};
	EXPECT_FALSE(ringReachesStructure(necromancerAt(-48.01f, 0.0f), 5.0f, &tower, 1u, kTestMath));
	EXPECT_TRUE(ringReachesStructure(necromancerAt(-48.01f, 0.0f), 50.0f, &tower, 1u, kTestMath));

	const PartSpec barracks[] = {
		{ShapeKind::Cylinder, 0.0f, 0.0f, 0.0f, 8.0f, 8.0f, 10.0f, 1.0f, 0.0f},
		{ShapeKind::Box, 6.27f, -14.2f, 0.0f, 38.7f, 58.0f, 68.0f, 1.0f, 0.0f},
	};
	EXPECT_TRUE(ringReachesStructure(necromancerAt(-48.0f, 0.44f), 5.0f, barracks, 2u, kTestMath));
	EXPECT_FALSE(ringReachesStructure(necromancerAt(-24.5f, -89.5f), 5.0f, barracks, 2u, kTestMath));
	EXPECT_TRUE(ringReachesStructure(necromancerAt(-24.5f, -89.5f), 50.0f, barracks, 2u, kTestMath));
}

TEST(BuildingReachRulesTest, ARingAroundTheStrikerMissesABuildingWhosePartsAreAllHidden)
{
	using namespace BuildingReachRules;
	const Striker inside{0.0f, 0.0f, 16.0f, 11.0f};
	EXPECT_FALSE(ringReachesStructure(inside, 50.0f, nullptr, 0u, kTestMath));
	EXPECT_TRUE(isPlainShape({}));
	EXPECT_FALSE(isPlainShape({.additional = true}));
	EXPECT_FALSE(isPlainShape({.offset = true}));
	EXPECT_FALSE(isPlainShape({.box = true}));
	EXPECT_FALSE(isPlainShape({.active = false}));
	EXPECT_FALSE(isPlainShape({.bookending = true}));
	EXPECT_FALSE(isPlainShape({.scripted = true}));
	EXPECT_FALSE(isPlainShape({.upgraded = true}));
}

TEST(BuildingReachRulesTest, InfantryMeleeApproachRangeCapsAtStandardMeleeRange)
{
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(20.0f, true, true, true), 11.5f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(25.0f, true, true, true), 11.5f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(11.5f, true, true, true), 11.5f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(10.0f, true, true, true), 10.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(25.0f, true, true, false), 25.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(35.0f, true, true, false), 35.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(25.0f, true, false, true), 25.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(30.0f, true, false, true), 30.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(350.0f, false, true, true), 350.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(36.0f, true, true, true, true), 36.0f);
	EXPECT_FLOAT_EQ(BuildingReachRules::approachAttackRange(36.0f, true, true, true, false), 11.5f);
}

TEST(BuildingReachRulesTest, MeleeInitialAimDefersOneFrameWithoutSlowingRepeatSwings)
{
	EXPECT_FALSE(BuildingReachRules::skipsContactAimOnEnter(true, true, true));
	EXPECT_FALSE(BuildingReachRules::skipsContactAimOnEnter(true, false, false));
	EXPECT_TRUE(BuildingReachRules::skipsContactAimOnEnter(true, false, true));
	EXPECT_TRUE(BuildingReachRules::skipsContactAimOnEnter(false, true, false));

	EXPECT_EQ(BuildingReachRules::meleeAimReadyFrame(true, false, 18u), 19u);
	EXPECT_EQ(BuildingReachRules::meleeAimReadyFrame(true, true, 24u), 0u);
	EXPECT_EQ(BuildingReachRules::meleeAimReadyFrame(false, false, 18u), 0u);
}

TEST(BuildingReachRulesTest, ReadyRangedMemberAimsAgainOnlyForANewTarget)
{
	using namespace BuildingReachRules;
	EXPECT_EQ(rangedAimReadyFrame(needsRangedMemberAim(false, true, false, 19u, true), true, 50u), 50u);
	EXPECT_EQ(rangedAimReadyFrame(needsRangedMemberAim(false, true, false, 19u, false), true, 50u), 0u);
	EXPECT_EQ(rangedAimReadyFrame(needsRangedMemberAim(false, true, false, 19u, true), false, 50u), 0u);
	EXPECT_FALSE(needsRangedMemberAim(false, false, false, 19u, true));
	EXPECT_FALSE(needsRangedMemberAim(true, true, false, 19u, true));
}

TEST(BuildingReachRulesTest, RangedMemberAimsOnceAfterItsInitialClipIsReady)
{
	using namespace BuildingReachRules;
	EXPECT_TRUE(needsRangedMemberAim(false, true, false, 0u));
	EXPECT_FALSE(needsRangedMemberAim(false, false, false, 0u));
	EXPECT_FALSE(needsRangedMemberAim(false, true, true, 0u));
	EXPECT_FALSE(needsRangedMemberAim(true, true, false, 0u));
	EXPECT_FALSE(needsRangedMemberAim(false, true, false, 19u));
	EXPECT_EQ(rangedAimReadyFrame(true, true, 18u), 18u);
	EXPECT_EQ(rangedAimReadyFrame(true, false, 18u), 0u);
	EXPECT_EQ(rangedAimReadyFrame(false, true, 18u), 0u);
	EXPECT_TRUE(waitingForInitialClipAim(18u, 20u));
	EXPECT_TRUE(waitingForInitialClipAim(20u, 20u));
	EXPECT_FALSE(waitingForInitialClipAim(21u, 20u));
}

TEST(BuildingReachRulesTest, ReadyRangedMemberStartsItsShotOnTheFirstEvenFrameFromItsEntry)
{
	using namespace BuildingReachRules;
	EXPECT_TRUE(startsRangedShotOnEvenFrame(true, true));
	EXPECT_FALSE(startsRangedShotOnEvenFrame(true, false));
	EXPECT_FALSE(startsRangedShotOnEvenFrame(false, true));
	EXPECT_EQ(rangedAimReadyFrame(true, true, 26u), 26u);
	EXPECT_EQ(hordeMemberFireStartFrame(rangedAimReadyFrame(true, true, 26u)), 26u);
	EXPECT_EQ(rangedAimReadyFrame(true, true, 27u), 27u);
	EXPECT_EQ(hordeMemberFireStartFrame(rangedAimReadyFrame(true, true, 27u)), 28u);
}

TEST(BuildingReachRulesTest, AnOrderedHordeHandsItsTargetToRangedMembersOneFrameLater)
{
	using namespace BuildingReachRules;
	EXPECT_TRUE(holdsRangedOrder(26u, 26u, false));
	EXPECT_FALSE(handsOverRangedOrder(26u, 26u, false));
	EXPECT_FALSE(holdsRangedOrder(27u, 26u, false));
	EXPECT_TRUE(handsOverRangedOrder(27u, 26u, false));
	EXPECT_FALSE(handsOverRangedOrder(28u, 26u, false));
	EXPECT_FALSE(holdsRangedOrder(26u, 26u, true));
	EXPECT_FALSE(handsOverRangedOrder(27u, 26u, true));
	EXPECT_FALSE(holdsRangedOrder(0u, 0u, false));
	EXPECT_FALSE(handsOverRangedOrder(1u, 0u, false));
}

TEST(BuildingReachRulesTest, AHordeHandsItsOwnTargetToRangedMembersOneFrameLater)
{
	using namespace BuildingReachRules;
	for (unsigned int picked : {12u, 13u, 14u})
	{
		const unsigned int held = rangedHandOverFrame(false, false, true, picked);
		EXPECT_TRUE(holdsRangedOrder(picked, held, false)) << picked;
		EXPECT_FALSE(holdsRangedOrder(picked + 1u, held, false)) << picked;
		EXPECT_TRUE(handsOverRangedOrder(picked + 1u, held, false)) << picked;
		EXPECT_FALSE(holdsRangedOrder(picked, held, true)) << picked;
	}
	EXPECT_EQ(rangedHandOverFrame(false, false, false, 12u), 0u);
	EXPECT_EQ(rangedHandOverFrame(true, false, false, 26u), 26u);
	EXPECT_EQ(rangedHandOverFrame(true, true, false, 11u), 0u);
}

TEST(BuildingReachRulesTest, RepeatedOrdersOnTheSameEnemyKeepTheFirstHandOver)
{
	using namespace BuildingReachRules;
	unsigned int held = rangedHandOverFrame(true, false, false, 26u);
	for (unsigned int again : {27u, 28u, 29u})
	{
		held = repeatedHandOverFrame(true, held, rangedHandOverFrame(true, false, false, again));
		EXPECT_EQ(held, 26u) << again;
		EXPECT_FALSE(holdsRangedOrder(again, held, false)) << again;
	}
	EXPECT_EQ(repeatedHandOverFrame(false, held, 40u), 40u);
	EXPECT_EQ(repeatedHandOverFrame(true, 0u, 40u), 0u);
}

TEST(BuildingReachRulesTest, ArchersKeepTheirVictimWhenItsHordeIsOrderedAgain)
{
	using namespace BuildingReachRules;
	EXPECT_TRUE(keepsVictimOnOrder(true, true, false, true));
	EXPECT_TRUE(keepsVictimOnOrder(true, false, true, false));
	EXPECT_FALSE(keepsVictimOnOrder(true, false, true, true));
	EXPECT_FALSE(keepsVictimOnOrder(true, false, false, false));
	EXPECT_FALSE(keepsVictimOnOrder(false, true, true, false));
}

TEST(BuildingReachRulesTest, MinimumRangeIncludesOffsetParts)
{
	using namespace BuildingReachRules;
	const PartSpec parts[] = {
		{ShapeKind::Cylinder, 0, 0, 0, 8, 8, 0, 1, 0},
		{ShapeKind::Box, 6.27f, -14.2f, 0, 38.7f, 58, 0, 1, 0},
		{ShapeKind::Box, -23.3f, 37.6f, 0, 12.25f, 12.25f, 0, 1, 0}
	};
	const PartSpec tower{ShapeKind::Cylinder, 0, 0, 0, 30, 30, 0, 1, 0};
	EXPECT_FLOAT_EQ(compoundBoundingCircleRadius2D(0, 0, &tower, 1, kTestMath), 30);
	const float radius = compoundBoundingCircleRadius2D(0, 0, parts, 3, kTestMath);
	EXPECT_NEAR(radius, 85.25f, 0.02f);
	EXPECT_LT(220.5f - radius - 32.65f, 150);
	EXPECT_GE(268.0f - radius - 32.65f, 150);
}

TEST(BuildingReachRulesTest, AShooterMeasuresOneBoxByItsOutline)
{
	using namespace BuildingReachRules;
	constexpr float troll = 17.6f;
	constexpr float range = 250.0f;
	const PartSpec nearFarm{ShapeKind::Box, 1300.0f, 2278.2f, 0, 48, 35, 0, 1, 0};
	const PartSpec farFarm{ShapeKind::Box, 1300.0f, 3388.2f, 0, 48, 35, 0, 1, 0};
	EXPECT_NEAR(shotGapToBuilding(1255, 2585, troll, 1300, 2285, &nearFarm, 1, kTestMath) - range, -2.6f, 0.05f);
	EXPECT_NEAR(shotGapToBuilding(1205, 3095, troll, 1300, 3395, &farFarm, 1, kTestMath) - range, -14.0f, 0.05f);
	EXPECT_NEAR(shotGapToBuilding(1195, 3085, troll, 1300, 3395, &farFarm, 1, kTestMath) - range, -1.9f, 0.05f);
}

TEST(BuildingReachRulesTest, AShooterMeasuresSeveralShapesByTheCircleAroundThem)
{
	using namespace BuildingReachRules;
	const PartSpec barracks[] = {
		{ShapeKind::Cylinder, 0, 0, 0, 8, 8, 0, 1, 0},
		{ShapeKind::Box, 6.27f, -14.2f, 0, 38.7f, 58, 0, 1, 0},
		{ShapeKind::Box, -23.3f, 37.6f, 0, 12.25f, 12.25f, 0, 1, 0}
	};
	EXPECT_NEAR(shotGapToBuilding(75, 0, 20, 0, 0, barracks, 3, kTestMath) - 20.0f, -50.3f, 0.1f);
	EXPECT_NEAR(shotGapToBuilding(0, 200, 20, 0, 0, barracks, 3, kTestMath), 200.0f - 85.25f - 20.0f, 0.02f);
}

TEST(BuildingReachRulesTest, OnlyFreeLongRangeWeaponsMeasureTheWholeBuilding)
{
	using namespace BuildingReachRules;
	const BuildingShot shot{.structure = true};
	EXPECT_TRUE(measuresWholeBuilding(shot));
	const auto without = [&](auto change) { BuildingShot other = shot; change(other); return measuresWholeBuilding(other); };
	EXPECT_FALSE(without([](auto& s) { s.structure = false; }));
	EXPECT_FALSE(without([](auto& s) { s.contactWeapon = true; }));
	EXPECT_FALSE(without([](auto& s) { s.minimumRange = 100.0f; }));
	EXPECT_FALSE(without([](auto& s) { s.wall = true; }));
	EXPECT_FALSE(without([](auto& s) { s.hordeAnchor = true; }));
	EXPECT_FALSE(without([](auto& s) { s.unmeasuredSingleShape = true; }));
}

TEST(BuildingReachRulesTest, OnlyStraightSingleBoxesAndCylindersWereMeasured)
{
	using namespace BuildingReachRules;
	const auto unmeasured = [](ShapeKind kind, float shift, float cosAngle, float sinAngle) {
		const PartSpec part{kind, 100.0f, 100.0f + shift, 0, 48, 35, 0, cosAngle, sinAngle};
		return isUnmeasuredSingleShape(100.0f, 100.0f, &part, 1);
	};
	EXPECT_FALSE(unmeasured(ShapeKind::Box, -6.8f, 1, 0));
	EXPECT_FALSE(unmeasured(ShapeKind::Cylinder, -6.8f, 0, 1));
	EXPECT_FALSE(unmeasured(ShapeKind::Box, 0.0f, -1, 0));
	EXPECT_TRUE(unmeasured(ShapeKind::Box, 6.8f, -1, 0));
	EXPECT_TRUE(unmeasured(ShapeKind::Box, 0.0f, 0, 1));
	EXPECT_TRUE(unmeasured(ShapeKind::Sphere, 0.0f, 1, 0));
	const PartSpec two[] = {{ShapeKind::Sphere, 100, 100, 0, 8, 8, 0, 0, 1}, {ShapeKind::Box, 100, 100, 0, 8, 8, 0, 0, 1}};
	EXPECT_FALSE(isUnmeasuredSingleShape(100.0f, 100.0f, two, 2));
}

TEST(BuildingReachRulesTest, SiegeBetweenOutlineAndCircleIsTooClose)
{
	using namespace BuildingReachRules;
	EXPECT_LT(circleGapSquared2D(220.5f, 0, 32.65f, 85.06f, kTestMath), 150.0f * 150.0f);
	EXPECT_GE(circleGapSquared2D(268.0f, 0, 32.65f, 85.06f, kTestMath), 150.0f * 150.0f);
	EXPECT_FLOAT_EQ(circleGapSquared2D(10.0f, 0, 32.65f, 85.06f, kTestMath), 0.0f);
}

TEST(BuildingReachRulesTest, AMountedHeroWalkingAtABuildingUsesTheShortApproachRange)
{
	using BuildingReachRules::approachAttackRange;
	EXPECT_FLOAT_EQ(approachAttackRange(25.0f, true, false, true, false, true), 11.5f);
	EXPECT_FLOAT_EQ(approachAttackRange(25.0f, true, false, true, false, false), 25.0f);
	EXPECT_FLOAT_EQ(approachAttackRange(25.0f, true, false, false, false, true), 25.0f);
}

TEST(BuildingReachRulesTest, AHordeMemberIsAimedWithinHalfOneFrameOfTurning)
{
	using BuildingReachRules::hordeMemberAimTolerance;
	EXPECT_FLOAT_EQ(hordeMemberAimTolerance(0.0f, 45.0f), 22.5f);
	EXPECT_FLOAT_EQ(hordeMemberAimTolerance(0.0f, 120.0f), 60.0f);
	EXPECT_FLOAT_EQ(hordeMemberAimTolerance(0.0f, 72.0f), 36.0f);
	EXPECT_FLOAT_EQ(hordeMemberAimTolerance(30.0f, 45.0f), 30.0f);
}

TEST(BuildingReachRulesTest, AHordeMemberAimsForOneFrameAndTwoMorePerFrameOfTurning)
{
	using BuildingReachRules::hordeMemberAimDuration;
	const struct { float angle, rate; unsigned int frames; } cases[] = {
		{0.0f, 45.0f, 1u}, {21.1f, 45.0f, 1u}, {22.4f, 45.0f, 1u}, {23.6f, 45.0f, 3u},
		{37.7f, 45.0f, 3u}, {64.8f, 45.0f, 3u}, {68.0f, 45.0f, 5u}, {77.5f, 45.0f, 5u},
		{59.8f, 120.0f, 1u}, {61.9f, 120.0f, 3u}, {175.7f, 120.0f, 3u},
		{17.8f, 36.0f, 1u}, {19.0f, 36.0f, 3u}, {55.3f, 36.0f, 5u}, {103.9f, 36.0f, 7u},
		{90.0f, 0.0f, 1u},
	};
	for (const auto& c : cases)
		EXPECT_EQ(hordeMemberAimDuration(c.angle, 0.0f, c.rate), c.frames) << c.angle << " at " << c.rate;
}

TEST(BuildingReachRulesTest, AHordeMemberStartsItsBlowOnAnEvenFrame)
{
	using BuildingReachRules::hordeMemberFireStartFrame;
	EXPECT_EQ(hordeMemberFireStartFrame(13u), 14u);
	EXPECT_EQ(hordeMemberFireStartFrame(14u), 14u);
	EXPECT_EQ(hordeMemberFireStartFrame(15u), 16u);
}

TEST(BuildingReachRulesTest, SiegeGoalAndFiringMinimumUseTheMajorRadius)
{
	using namespace BuildingReachRules;
	const auto check = [](bool siege, float minimum, float distance, bool tooClose, bool validGoal)
	{
		const float radius = minimumRangeSourceRadius(siege, 29, testSqrt(29 * 29 + 15 * 15));
		const float gap = circleGapSquared2D(distance, 0, radius, 30, kTestMath);
		const float goalMinimum = minimum + 2.5f;
		EXPECT_EQ(gap < minimum * minimum, tooClose);
		EXPECT_EQ(gap >= goalMinimum * goalMinimum, validGoal);
	};
	check(true, 97.5f, 160.1f, false, true);
	check(true, 97.5f, 158.9f, false, false);
	check(true, 147.5f, 210.1f, false, true);
	check(false, 100, 160.1f, true, false);
	check(false, 100, 164, false, false);
	check(false, 100, 166, false, true);
}

TEST(BuildingReachRulesTest, SiegeGoalsUseTheAuthoredMinimumAgainstUnits)
{
	using namespace BuildingReachRules;
	const float radius = minimumRangeSourceRadius(true, 29, testSqrt(29 * 29 + 15 * 15));
	const float goalMinimum = 150.0f;
	EXPECT_LT(circleGapSquared2D(186.6f, 0, radius, 8, kTestMath), goalMinimum * goalMinimum);
	EXPECT_GE(circleGapSquared2D(187.1f, 0, radius, 8, kTestMath), goalMinimum * goalMinimum);
}

TEST(BuildingReachRules, SiegeGapRunsFromTheTurnedBoxToTheCircleOfTheTarget)
{
	using namespace BuildingReachRules;
	const SiegeBox ballista{40.0f, 15.0f, -22.5f};
	const MathOps math{testSqrt};
	const auto gap = [&](float x, float y) { return siegeBoxGap(x, y, 1.0f, 0.0f, ballista, 8.0f, math); };
	EXPECT_NEAR(gap(145, 0), 97.0f, 0.001f);
	EXPECT_NEAR(gap(-180, 0), 87.0f, 0.001f);
	EXPECT_NEAR(gap(-200, 0), 107.0f, 0.001f);
	EXPECT_NEAR(gap(-5, 125), 102.0f, 0.001f);
	EXPECT_NEAR(gap(85, 115), 95.782f, 0.001f);
	EXPECT_NEAR(gap(95, 115), 101.253f, 0.001f);
}

TEST(BuildingReachRules, SiegeGapTurnsWithTheFacingAndOverlapsAtTheSameCentre)
{
	using namespace BuildingReachRules;
	const SiegeBox ballista{40.0f, 15.0f, -22.5f};
	const MathOps math{testSqrt};
	EXPECT_NEAR(siegeBoxGap(0, 145, 0.0f, 1.0f, ballista, 8.0f, math), 97.0f, 0.001f);
	EXPECT_NEAR(siegeBoxGap(-145, 0, -1.0f, 0.0f, ballista, 8.0f, math), 97.0f, 0.001f);
	EXPECT_LT(siegeBoxGap(0, 0, 1.0f, 0.0f, ballista, 8.0f, math), 0.0f);
}

TEST(BuildingReachRules, SiegeGoalMayLieAQuarterCellInsideTheMinimumRange)
{
	using namespace BuildingReachRules;
	const MathOps math{testSqrt};
	const SiegeBox ballista{40.0f, 15.0f, -22.5f};
	const SiegeBox mangonel{29.0f, 15.0f, 0.0f};
	const auto accepts = [&](const SiegeBox& box, float x, float y) {
		return siegeGoalFarEnough(siegeBoxGap(x, y, 1.0f, 0.0f, box, 8.0f, math), 97.5f);
	};
	EXPECT_FALSE(accepts(ballista, 85, 115));
	EXPECT_TRUE(accepts(ballista, 95, 115));
	EXPECT_FALSE(accepts(mangonel, 65, 115));
	EXPECT_TRUE(accepts(mangonel, 75, 115));
	EXPECT_TRUE(siegeGoalFarEnough(97.5f, 97.5f));
	EXPECT_FALSE(siegeGoalFarEnough(97.4f, 97.5f));
}

TEST(BuildingReachRules, ATurningSiegeBoxCanComeTooClose)
{
	using namespace BuildingReachRules;
	const MathOps math{testSqrt};
	const SiegeBox ballista{40.0f, 15.0f, -22.5f};
	const SiegeBox mangonel{29.0f, 15.0f, 0.0f};
	const auto gap = [&](const SiegeBox& box, float x, float y, float degrees) {
		const float facing = degrees * 3.14159265f / 180.0f;
		return siegeBoxGap(x, y, std::cos(facing), std::sin(facing), box, 8.0f, math);
	};
	EXPECT_NEAR(gap(ballista, 115, 95, -166), 59.7f, 0.3f);
	EXPECT_NEAR(gap(ballista, 155, 115, -153), 98.7f, 0.1f);
	EXPECT_NEAR(gap(mangonel, -135, -5, 4.8f), 97.9f, 0.1f);
	EXPECT_NEAR(gap(mangonel, -135, -5, 12.0f), 96.1f, 0.1f);
	EXPECT_TRUE(siegeGoalFarEnough(gap(mangonel, -135, -5, 4.8f), 97.5f));
	EXPECT_FALSE(siegeGoalFarEnough(gap(mangonel, -135, -5, 12.0f), 97.5f));
	for (float degrees = 90.0f; degrees <= 194.0f; degrees += 7.2f)
		EXPECT_TRUE(siegeGoalFarEnough(gap(mangonel, -135, -35, degrees), 97.5f)) << degrees;
}

TEST(BuildingReachRules, OnlyALoadedSiegeEngineLeavesItsTargetByTheTurnedBox)
{
	using BuildingReachRules::StandingSiege;
	EXPECT_TRUE((StandingSiege{.againstOwnTarget = true}.isMeasuredByTurnedBox()));
	EXPECT_FALSE((StandingSiege{.againstOwnTarget = true, .reloadsAfterShot = true}.isMeasuredByTurnedBox()));
	EXPECT_FALSE((StandingSiege{.againstOwnTarget = true, .againstWall = true}.isMeasuredByTurnedBox()));
	EXPECT_FALSE((StandingSiege{}.isMeasuredByTurnedBox()));
}

TEST(BuildingReachRules, SiegeGoalReachesFromTheTurnedBoxToTheMaximumRange)
{
	using namespace BuildingReachRules;
	const MathOps math{testSqrt};
	const SiegeBox ballista{40.0f, 15.0f, -22.5f};
	const SiegeBox catapult{29.0f, 15.0f, 0.0f};
	const auto accepts = [&](const SiegeBox& box, float distance, float cosAngle, float sinAngle) {
		return siegeGoalNearEnough(siegeBoxGap(distance, 0, cosAngle, sinAngle, box, 8.0f, math), 0.0f, 497.5f);
	};
	EXPECT_TRUE(accepts(catapult, 533, 1, 0));
	EXPECT_FALSE(accepts(catapult, 535, 1, 0));
	EXPECT_TRUE(accepts(catapult, 520, 0, 1));
	EXPECT_FALSE(accepts(catapult, 523, 0, 1));
	EXPECT_TRUE(accepts(ballista, 545, 1, 0));
	EXPECT_FALSE(accepts(ballista, 555, 1, 0));
	EXPECT_TRUE(accepts(ballista, 585, -1, 0));
	EXPECT_FALSE(accepts(ballista, 595, -1, 0));
	EXPECT_FALSE(siegeGoalNearEnough(495.0f, 60.0f, 497.5f));
}
