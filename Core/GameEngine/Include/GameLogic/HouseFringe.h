#pragma once

#include <string_view>

namespace HouseFringe
{
struct Obstacle
{
	bool structure = false;
	bool selectable = false;
	bool wallOrGate = false;
	std::string_view side;
};

inline bool belongsToAPeople(std::string_view side)
{
	return !side.empty() && side != "Neutral" && side != "Civilian";
}

inline bool isBuilding(const Obstacle& obstacle)
{
	return obstacle.structure && obstacle.selectable && !obstacle.wallOrGate && belongsToAPeople(obstacle.side);
}

enum class Cover { Clear, Building, OtherObstacle, Cliff, Closed };
enum class Standing { Everything, OnlyBuildings, NoBuildings };

inline Cover obstacleCover(bool onlyBuildings)
{
	return onlyBuildings ? Cover::Building : Cover::OtherObstacle;
}

inline bool stands(Cover cover, Standing standing)
{
	if (cover == Cover::Clear)
		return false;
	return standing == Standing::Everything || (cover == Cover::Building) == (standing == Standing::OnlyBuildings);
}

template<class CoverAt>
bool isNarrow(int x, int y, Standing standing, const CoverAt& coverAt)
{
	int open = 0;
	int openStraight = 0;
	bool besideObstacle = false;
	bool besideCliff = false;
	for (int stepX = -1; stepX <= 1; ++stepX)
		for (int stepY = -1; stepY <= 1; ++stepY)
		{
			if (stepX == 0 && stepY == 0)
				continue;
			const bool straight = stepX == 0 || stepY == 0;
			const Cover cover = coverAt(x + stepX, y + stepY);
			const bool filled = stands(cover, standing);
			open += !filled;
			openStraight += straight && !filled;
			besideObstacle = besideObstacle ||
				(straight && filled && (cover == Cover::Building || cover == Cover::OtherObstacle));
			besideCliff = besideCliff || (filled && cover == Cover::Cliff);
		}
	return besideObstacle || besideCliff || openStraight < 2 || open < 4;
}

template<class CoverAt>
bool blocks(int x, int y, const CoverAt& coverAt)
{
	return isNarrow(x, y, Standing::NoBuildings, coverAt) ||
		(isNarrow(x, y, Standing::Everything, coverAt) && !isNarrow(x, y, Standing::OnlyBuildings, coverAt));
}
}
