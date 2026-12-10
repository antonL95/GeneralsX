#include <gtest/gtest.h>

#include "GameLogic/VersionGrid.h"

namespace
{
const CellBox Near{2, 2, 5, 5};
const CellBox Far{10, 10, 12, 12};

VersionGrid madeGrid()
{
	VersionGrid grid;
	grid.reset(16, 16);
	return grid;
}
}

TEST(VersionGridTest, UntouchedBoxIsUnchanged)
{
	VersionGrid grid = madeGrid();
	const std::uint32_t since = grid.serial();
	EXPECT_TRUE(grid.unchangedSince(Near, since));
}

TEST(VersionGridTest, CellBumpInvalidatesOnlyCoveringBoxes)
{
	VersionGrid grid = madeGrid();
	const std::uint32_t since = grid.serial();
	grid.bumpCell(5, 5);
	EXPECT_FALSE(grid.unchangedSince(Near, since));
	EXPECT_TRUE(grid.unchangedSince(Far, since));
	EXPECT_TRUE(grid.unchangedSince(Near, grid.serial()));
}

TEST(VersionGridTest, BoxesAndBumpsStayInsideTheGrid)
{
	VersionGrid grid = madeGrid();
	const std::uint32_t since = grid.serial();
	grid.bumpCell(-1, 3);
	grid.bumpCell(3, 16);
	EXPECT_TRUE(grid.unchangedSince(CellBox{-100, -100, 100, 100}, since));
	grid.bumpCell(0, 0);
	EXPECT_FALSE(grid.unchangedSince(CellBox{-100, -100, 1, 1}, since));
	EXPECT_TRUE(grid.unchangedSince(CellBox{14, 14, 100, 100}, since));
}

TEST(VersionGridTest, ResetInvalidatesEverythingMadeBefore)
{
	VersionGrid grid = madeGrid();
	const std::uint32_t since = grid.serial();
	grid.reset(16, 16);
	EXPECT_FALSE(grid.unchangedSince(Near, since));
}
