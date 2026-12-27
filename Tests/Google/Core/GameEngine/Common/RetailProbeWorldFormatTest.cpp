#include <gtest/gtest.h>

#include "GameLogic/RetailProbeWorldFormat.h"

TEST(RetailProbeWorldFormat, WritesAllFieldsInOriginalOrder)
{
	RetailProbeWorld::ObjectRow row;
	row.frame = 42;
	row.id = 17;
	row.templateName = "GondorFighter";
	row.owner = 3;
	row.posX = 100.5f;
	row.posY = 200.25f;
	row.posZ = 10.0f;
	row.heading = 1.5f;
	row.health = 350.0f;
	row.maxHealth = 350.0f;
	row.aiState = 16;
	row.goalObj = 29;
	row.hasLocType = true;
	row.locType = 1;
	row.hasLocGoal = true;
	row.locGoalX = 300.0f;
	row.locGoalY = 400.0f;
	row.locGoalZ = 10.0f;
	row.hasMoveSpeed = true;
	row.moveSpeed = 6.25f;
	row.hasWeapon = true;
	row.weaponSlot = 0;
	row.weaponName = "GondorSword";
	row.hasContainedBy = true;
	row.containedBy = 15;
	row.hasHorde = true;
	row.horde = 15;
	row.hasStealth = true;
	row.stealthed = true;
	row.detected = false;
	row.canStealth = true;
	row.camouflaged = true;
	row.hasMemberState = true;
	row.memberAiState = 16;
	row.memberSubState = "engaged";
	row.hasGoal = true;
	row.goalX = 1420.0f;
	row.goalY = 3650.0f;
	row.goalZ = 12.5f;
	row.hasRequestedDestination = true;
	row.requestedDestinationX = 1425.0f;
	row.requestedDestinationY = 3655.0f;
	row.requestedDestinationZ = 0.0f;
	row.attackStep = "fire";
	row.orderFrame = 26;
	row.windUpFrame = 28;
	row.attributeModifiers = {"MordorOrcWarriorLargeGroupBonus", "GothmogIronHand"};

	EXPECT_EQ(
		RetailProbeWorld::formatObjectRow(row),
		"42\t17\tGondorFighter\towner=3\tpos=100.5000,200.2500,10.0000\theading=1.5000\thealth=350.0000\tmaxhealth=350.0000\taistate=16"
		"\tgoalobj=29\tloctype=1\tlocgoal=300.0000,400.0000,10.0000\tmove_speed=6.2500\tweapon_slot=0\tweapon=GondorSword\tcontained_by=15\thorde=15"
		"\tstealth=1,0,1,1\tmember_state=16,engaged\tgoal=1420.0000,3650.0000,12.5000\treqdest=1425.0000,3655.0000,0.0000\tattack_step=fire\torder_frame=26\twindup_frame=28\tattribute_modifiers=MordorOrcWarriorLargeGroupBonus;GothmogIronHand\n");
}

TEST(RetailProbeWorldFormat, WritesDashForAbsentOptionalFields)
{
	RetailProbeWorld::ObjectRow row;
	row.prefix = "PROBE\t";
	row.frame = 5;
	row.id = 9;
	row.templateName = "GondorFarm";
	row.owner = 1;
	row.health = 1500.0f;
	row.maxHealth = 1500.0f;
	row.aiState = -1;
	row.goalObj = 0;

	EXPECT_EQ(
		RetailProbeWorld::formatObjectRow(row),
		"PROBE\t5\t9\tGondorFarm\towner=1\tpos=0.0000,0.0000,0.0000\theading=0.0000\thealth=1500.0000\tmaxhealth=1500.0000\taistate=-1"
		"\tgoalobj=0\tloctype=-\tlocgoal=-\tmove_speed=-\tweapon_slot=-\tweapon=-\tcontained_by=-\thorde=-\tstealth=-\tmember_state=-\tgoal=-\treqdest=-\tattack_step=-\torder_frame=-\twindup_frame=-\tattribute_modifiers=-\n");
}

TEST(RetailProbeWorldFormat, WritesGlobalResourcesRow)
{
	EXPECT_EQ(
		RetailProbeWorld::formatGlobalResourcesRow("", 43, 3, 99500),
		"43\t0\tglobal\towner=3\tresources=99500\n");
	EXPECT_EQ(
		RetailProbeWorld::formatGlobalResourcesRow("PROBE\t", 7, 4, 1000),
		"PROBE\t7\t0\tglobal\towner=4\tresources=1000\n");
}

TEST(RetailProbeWorldFormat, AMemberKeepsItsFirstHandOverUntilTheHordeIsOrderedAgain)
{
	using RetailProbeWorld::tracedHandOver;
	EXPECT_EQ(tracedHandOver(0u, 26u, 27u), 27u);
	EXPECT_EQ(tracedHandOver(27u, 26u, 45u), 27u);
	EXPECT_EQ(tracedHandOver(27u, 60u, 61u), 61u);
	EXPECT_EQ(tracedHandOver(27u, 0u, 45u), 45u);
}
