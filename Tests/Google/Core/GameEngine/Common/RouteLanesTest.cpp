#include "GameLogic/BlockRoute.h"
#include "GameLogic/CellRoute.h"
#include "GameLogic/RouteStraightening.h"
#include "RouteFixtures.h"

#include <gtest/gtest.h>

#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>

using namespace RouteFixtures;

namespace
{
void expectRouteAndPath(const Lane& lane)
{
	const Map map(lane);
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	const auto& route = blocks.find(map, lane.start, lane.ordered, lane.end);
	EXPECT_EQ(route, lane.blocks);
	EXPECT_EQ(cells.find(map, {lane.body, lane.horde}, lane.start, lane.end, route), expand(lane.corners));
}

std::vector<Box> readBoxes(const std::string& values)
{
	std::istringstream in(values);
	std::vector<Box> boxes;
	for (Box box{}; in >> box.x0 >> box.y0 >> box.x1 >> box.y1;)
		boxes.push_back(box);
	return boxes;
}

bool readLane(std::istream& in, std::string& name, Lane& lane)
{
	for (std::string line; std::getline(in, line);)
	{
		const std::size_t space = line.find(' ');
		const std::string key = line.substr(0, space);
		const std::string values = space == std::string::npos ? "" : line.substr(space + 1);
		std::istringstream words(values);
		if (key == "lane")
			name = values;
		else if (key == "mover")
			words >> lane.body.radius >> lane.body.centered >> lane.horde;
		else if (key == "points")
			words >> lane.start.x >> lane.start.y >> lane.ordered.x >> lane.ordered.y >> lane.end.x >> lane.end.y;
		else if (key == "solid")
			lane.solid = readBoxes(values);
		else if (key == "pinched")
			lane.pinched = readBoxes(values);
		else if (key == "own")
			lane.own = readBoxes(values);
		else if (key == "enemy")
			lane.enemy = readBoxes(values);
		else if (key == "end")
			return true;
	}
	return false;
}

void writeCells(std::ostream& out, const char* key, const std::vector<RouteGrid::Cell>& cells)
{
	out << key;
	for (const RouteGrid::Cell& cell : cells)
		out << ' ' << cell.x << ' ' << cell.y;
	out << '\n';
}
}

TEST(RouteLanes, AnswersTheLaneFilesNamedByTheEnvironment)
{
	const char* input = std::getenv("ROUTE_LANES");
	const char* output = std::getenv("ROUTE_RESULTS");
	if (!input || !output)
		GTEST_SKIP() << "ROUTE_LANES and ROUTE_RESULTS name the files";
	std::ifstream in(input);
	std::ofstream out(output);
	ASSERT_TRUE(in && out);
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	std::vector<RouteGrid::Cell> kept;
	std::string name;
	for (Lane lane{}; readLane(in, name, lane); lane = {})
	{
		const Map map(lane);
		const CellRoute::Mover mover{lane.body, lane.horde};
		const auto& route = blocks.find(map, lane.start, lane.ordered, lane.end);
		const auto& path = cells.find(map, mover, lane.start, lane.end, route);
		RouteStraightening::keptCells(map, mover, path, kept);
		out << "lane " << name << '\n';
		writeCells(out, "blocks", route);
		writeCells(out, "path", path);
		writeCells(out, "kept", kept);
		out << "first";
		for (const BlockRoute::Listed& listed : blocks.listed())
			out << ' ' << listed.cell.x << ' ' << listed.cell.y << ' ' << listed.cost;
		out << "\nstate";
		for (int y = 0; y < map.height(); ++y)
			for (int x = 0; x < map.width(); ++x)
				if (const int cost = cells.costOf({x, y}); cost >= 0)
					out << ' ' << x << ' ' << y << ' ' << cost;
		out << '\n';
	}
}

TEST(RouteLanes, CrossesACliffTopWithNoPinchedChargeBesideIt)
{
	expectRouteAndPath(cliffTopSingle);
}

TEST(RouteLanes, TakesAHordeRoundAHill)
{
	expectRouteAndPath(cliffHillHorde);
}

TEST(RouteLanes, CrossesAShallowFordStraight)
{
	expectRouteAndPath(fordSingle);
}
