#include <gtest/gtest.h>

#include "GameLogic/PartitionGatherPlan.h"

#include <algorithm>
#include <cstdint>
#include <set>
#include <utility>
#include <vector>

namespace
{
using Cells = std::vector<int>;
using Pairs = std::set<std::pair<std::size_t, std::uint32_t>>;

struct Move
{
	std::uint32_t module;
	bool updates;
	bool collides;
	Cells cells;
};

bool overlap(const Cells &a, const Cells &b)
{
	return std::find_first_of(a.begin(), a.end(), b.begin(), b.end()) != a.end();
}

Pairs interleaved(std::vector<Cells> coverage, const std::vector<Move> &moves)
{
	Pairs pairs;
	for (std::size_t k = 0; k < moves.size(); ++k)
	{
		const Move &move = moves[k];
		if (move.updates)
			coverage[move.module] = move.cells;
		if (!move.collides)
			continue;
		for (std::uint32_t other = 0; other < coverage.size(); ++other)
			if (other != move.module && overlap(coverage[move.module], coverage[other]))
				pairs.emplace(k, other);
	}
	return pairs;
}

Pairs planned(std::vector<Cells> coverage, const std::vector<Move> &moves, int cellCount)
{
	PartitionGatherPlan plan;
	plan.clear(cellCount, static_cast<std::uint32_t>(coverage.size()));
	for (const Move &move : moves)
	{
		plan.addEntry(move.module, move.updates, move.collides, move.updates ? coverage[move.module] : Cells{});
		if (move.updates)
			coverage[move.module] = move.cells;
	}
	std::vector<std::vector<std::uint32_t>> residents(cellCount);
	for (std::uint32_t module = 0; module < coverage.size(); ++module)
		for (int cell : coverage[module])
			residents[cell].push_back(module);

	Pairs pairs;
	for (std::size_t k = 0; k < moves.size(); ++k)
	{
		if (!moves[k].collides)
			continue;
		plan.forEachPartner(k, coverage[moves[k].module],
			[&](int cell, auto &&visit)
			{
				for (std::uint32_t module : residents[cell])
					visit(module);
			},
			[&](std::uint32_t other) { pairs.emplace(k, other); });
	}
	return pairs;
}

std::uint32_t next(std::uint32_t &state)
{
	state ^= state << 13;
	state ^= state >> 17;
	state ^= state << 5;
	return state;
}

Cells randomCells(std::uint32_t &state, int side)
{
	const int x = static_cast<int>(next(state) % side);
	const int y = static_cast<int>(next(state) % side);
	const int width = 1 + static_cast<int>(next(state) % 3);
	const int height = 1 + static_cast<int>(next(state) % 3);
	Cells cells;
	for (int row = y; row < std::min(side, y + height); ++row)
		for (int column = x; column < std::min(side, x + width); ++column)
			cells.push_back(row * side + column);
	return cells;
}
}

TEST(PartitionGatherPlanTest, LeaveAndEnterSameCellBothOrders)
{
	const std::vector<Cells> start{{5}, {6}};
	const std::vector<Move> leaveFirst{{0, true, true, {9}}, {1, true, true, {5}}};
	const std::vector<Move> enterFirst{{1, true, true, {5}}, {0, true, true, {9}}};
	EXPECT_TRUE(interleaved(start, leaveFirst).empty());
	EXPECT_EQ(interleaved(start, enterFirst), (Pairs{{0, 0}}));
	EXPECT_EQ(planned(start, leaveFirst, 16), interleaved(start, leaveFirst));
	EXPECT_EQ(planned(start, enterFirst, 16), interleaved(start, enterFirst));
}

TEST(PartitionGatherPlanTest, ModuleProcessedTwiceSeesEachState)
{
	const std::vector<Cells> start{{1}, {2}, {3}};
	const std::vector<Move> moves{{0, true, true, {2}}, {1, false, true, {}}, {0, true, true, {3}}, {2, false, true, {}}};
	EXPECT_EQ(planned(start, moves, 8), interleaved(start, moves));
	EXPECT_EQ(interleaved(start, moves), (Pairs{{0, 1}, {1, 0}, {2, 2}, {3, 0}}));
}

TEST(PartitionGatherPlanTest, RandomScenesMatchTheInterleavedLoop)
{
	const int side = 32;
	std::uint32_t state = 0x9e3779b9u;
	for (int scene = 0; scene < 200; ++scene)
	{
		const std::uint32_t modules = 50 + next(state) % 351;
		std::vector<Cells> start;
		for (std::uint32_t module = 0; module < modules; ++module)
			start.push_back(next(state) % 10 == 0 ? Cells{} : randomCells(state, side));
		std::vector<Move> moves;
		const std::uint32_t dirty = next(state) % (modules + 20);
		for (std::uint32_t i = 0; i < dirty; ++i)
		{
			const std::uint32_t module = next(state) % modules;
			const bool updates = next(state) % 4 != 0;
			const bool collides = next(state) % 5 != 0;
			moves.push_back({module, updates, collides, updates ? randomCells(state, side) : Cells{}});
		}
		ASSERT_EQ(planned(start, moves, side * side), interleaved(start, moves)) << "scene " << scene;
	}
}
