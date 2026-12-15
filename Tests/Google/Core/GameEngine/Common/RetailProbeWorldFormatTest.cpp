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

	EXPECT_EQ(
		RetailProbeWorld::formatObjectRow(row),
		"42\t17\tGondorFighter\towner=3\tpos=100.5000,200.2500,10.0000\theading=1.5000\thealth=350.0000\tmaxhealth=350.0000\taistate=16"
		"\tgoalobj=29\tloctype=1\tlocgoal=300.0000,400.0000,10.0000\tmove_speed=6.2500\tweapon_slot=0\tweapon=GondorSword\tcontained_by=15\thorde=15\n");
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
		"\tgoalobj=0\tloctype=-\tlocgoal=-\tmove_speed=-\tweapon_slot=-\tweapon=-\tcontained_by=-\thorde=-\n");
}
