#pragma once

namespace HouseFringe
{
enum class Cover { Clear, OwnHouse, OtherObstacle, Closed };

template<class CoverAt>
bool isNarrow(int x, int y, bool houseStands, const CoverAt& coverAt)
{
	int open = 0;
	int openStraight = 0;
	bool besideObstacle = false;
	for (int stepX = -1; stepX <= 1; ++stepX)
		for (int stepY = -1; stepY <= 1; ++stepY)
		{
			if (stepX == 0 && stepY == 0)
				continue;
			const bool straight = stepX == 0 || stepY == 0;
			const Cover cover = coverAt(x + stepX, y + stepY);
			const bool clear = cover == Cover::Clear || (cover == Cover::OwnHouse && !houseStands);
			open += clear;
			openStraight += straight && clear;
			besideObstacle = besideObstacle || (straight && !clear && cover != Cover::Closed);
		}
	return besideObstacle || openStraight < 2 || open < 4;
}

template<class CoverAt>
bool isNarrowOnlyByHouse(int x, int y, const CoverAt& coverAt)
{
	return isNarrow(x, y, true, coverAt) && !isNarrow(x, y, false, coverAt);
}
}
