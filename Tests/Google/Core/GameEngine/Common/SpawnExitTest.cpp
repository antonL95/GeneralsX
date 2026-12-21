#include <gtest/gtest.h>
#include "GameLogic/SpawnExit.h"

namespace
{
struct Point
{
	float x, y;
};

struct Spawn
{
	Point position{12, 34};
	bool followingPath = false;
};

struct Exit
{
	int released = -1;
	void unreserveDoorForExit(int door) { released = door; }
	void exitObjectViaDoor(Spawn* spawn, int door)
	{
		EXPECT_EQ(door, 2);
		spawn->position = {1510, 1500};
		spawn->followingPath = true;
	}
};

TEST(SpawnExit, KeepsProductionPositionAndPath)
{
	Exit exit;
	Spawn spawn;
	finishSpawnExit(&exit, &spawn, 2, false);
	EXPECT_EQ(exit.released, -1);
	EXPECT_EQ(spawn.position.x, 1510);
	EXPECT_EQ(spawn.position.y, 1500);
	EXPECT_TRUE(spawn.followingPath);
}

TEST(SpawnExit, ReleasesDoorForReclaimedOrphan)
{
	Exit exit;
	Spawn spawn;
	finishSpawnExit(&exit, &spawn, 2, true);
	EXPECT_EQ(exit.released, 2);
	EXPECT_EQ(spawn.position.x, 12);
	EXPECT_EQ(spawn.position.y, 34);
	EXPECT_FALSE(spawn.followingPath);
}
}
