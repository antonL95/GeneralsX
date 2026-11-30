#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>

#include "WWMath/wwmath.h"

namespace RotwkGroupFormationLayout
{
inline constexpr int PRIORITY_COUNT = 13;
inline constexpr int MAX_SQUADS = 12;
inline constexpr int SQUAD_UNITS_PER_COLUMN = 12;
inline constexpr int MAX_SQUAD_MEMBERS = 36;
inline constexpr int MAX_ROWS = 10;
inline constexpr int MAX_ROW_MEMBERS = 6;
inline constexpr int MIN_ROW_UNITS = 2;
inline constexpr int MAX_ROW_UNITS = 6;
inline constexpr int SWAP_TRIES = 6;
inline constexpr float SWAP_GAIN = 0.3f;
inline constexpr float ALONG_SPREAD_WEIGHT = 0.25f;
inline constexpr float EDGE_FRACTION = 0.25f;
inline constexpr float FAR_AWAY = 1.0e9f;
inline constexpr float NEW_GROUP_END_X = 10.0f;

struct Params
{
	int columns;
	float columnWidth;
	float rowDepth;
	float squadSpacing;
};

struct Member
{
	int priority = 0;
	int width = 0;
	int depth = 0;
	bool hasLocomotor = true;
	float x = 0.0f;
	float y = 0.0f;
	float offsetX = 0.0f;
	float offsetY = 0.0f;
	bool placed = false;
};

inline bool endsPriorityClass(int priority)
{
	return priority % 3 == 0;
}

struct Row
{
	std::vector<std::size_t> members;
	int widthUnits = 0;
	int depthUnits = 0;
};

struct Squad
{
	std::vector<std::size_t> members;
	std::vector<Row> rows;
	int widthUnits = 0;
};

inline void packRows(Squad& squad, const std::vector<Member>& members, int rowCap)
{
	int rowIndex = 0;
	int widthSum = 0;
	squad.rows.assign(MAX_ROWS, Row{});
	for (int priority = 0; priority < PRIORITY_COUNT && rowIndex < MAX_ROWS; ++priority)
	{
		for (std::size_t index : squad.members)
		{
			const Member& member = members[index];
			if (member.priority != priority)
				continue;
			widthSum += member.width;
			if (widthSum > rowCap)
			{
				if (++rowIndex >= MAX_ROWS)
					break;
				widthSum = member.width;
			}
			Row& row = squad.rows[rowIndex];
			if (static_cast<int>(row.members.size()) < MAX_ROW_MEMBERS)
				row.members.push_back(index);
			squad.widthUnits = std::max(squad.widthUnits, widthSum);
		}
		if (endsPriorityClass(priority) && widthSum > 0)
		{
			++rowIndex;
			widthSum = 0;
		}
	}
	squad.rows.resize(std::min(rowIndex, MAX_ROWS));
	for (Row& row : squad.rows)
	{
		for (std::size_t index : row.members)
		{
			row.widthUnits += members[index].width;
			row.depthUnits = std::max(row.depthUnits, members[index].depth);
		}
	}
}

inline void placeSquad(const Squad& squad, std::vector<Member>& members, const Params& params, float squadX, float squadY)
{
	const float squadWidth = static_cast<float>(squad.widthUnits) * params.columnWidth;
	const float halfRow = params.rowDepth * 0.5f;
	int depthSum = 0;
	for (const Row& row : squad.rows)
	{
		const float rowX = (squadX - static_cast<float>(depthSum) * params.rowDepth) + halfRow;
		const float rowY = (squadWidth - static_cast<float>(row.widthUnits) * params.columnWidth) * 0.5f + squadY;
		int widthSum = 0;
		for (std::size_t index : row.members)
		{
			Member& member = members[index];
			float offsetX = rowX - static_cast<float>(member.depth) * params.rowDepth * 0.5f;
			float offsetY = (static_cast<float>(member.width) * 0.5f + static_cast<float>(widthSum)) * params.columnWidth + rowY;
			if (member.priority == 0)
			{
				offsetX *= 0.5f;
				offsetY *= 0.5f;
			}
			widthSum += member.width;
			member.offsetX = offsetX;
			member.offsetY = offsetY;
			member.placed = true;
		}
		depthSum += row.depthUnits;
	}
}

inline void heading(float startX, float startY, float endX, float endY, float& x, float& y)
{
	x = endX - startX;
	y = endY - startY;
	const float length = WWMath::SqrtfOrigin(x * x + y * y);
	if (length != 0.0f)
	{
		x /= length;
		y /= length;
	}
}

inline void toHeadingFrame(float headingX, float headingY, float& x, float& y)
{
	const float along = y * headingY + x * headingX;
	const float lateral = headingX * y - headingY * x;
	x = along;
	y = lateral;
}

inline void swapTowardPositions(std::vector<Member>& members, const std::vector<std::size_t>& order,
	const Params& params, float startX, float startY, float headingX, float headingY)
{
	if (order.empty())
		return;
	const Member& nearest = members[order.front()];
	const float projection = (nearest.y - startY) * headingY + (nearest.x - startX) * headingX;
	const float halfRow = params.rowDepth * 0.5f;
	const float anchorX = startX + halfRow * headingX + headingX * projection;
	const float anchorY = startY + halfRow * headingY + headingY * projection;
	const auto relative = [&](const Member& member, float& x, float& y) {
		x = member.x - anchorX;
		y = member.y - anchorY;
		toHeadingFrame(headingX, headingY, x, y);
	};
	for (std::size_t a : order)
	{
		if (!members[a].hasLocomotor)
			continue;
		int tries = SWAP_TRIES;
		bool retry = true;
		while (retry)
		{
			retry = false;
			--tries;
			Member& first = members[a];
			float firstX = 0.0f;
			float firstY = 0.0f;
			relative(first, firstX, firstY);
			const float firstLateral = std::fabs(first.offsetY - firstY);
			const float firstAlong = std::fabs(first.offsetX - firstX);
			bool after = false;
			for (std::size_t b : order)
			{
				if (b == a)
				{
					after = true;
					continue;
				}
				Member& second = members[b];
				if (!after || !second.hasLocomotor || second.priority != first.priority)
					continue;
				float secondX = 0.0f;
				float secondY = 0.0f;
				relative(second, secondX, secondY);
				const float secondLateral = std::fabs(second.offsetY - secondY);
				const float secondAlong = std::fabs(second.offsetX - secondX);
				const float firstInSecondLateral = std::fabs(second.offsetY - firstY);
				const float firstInSecondAlong = std::fabs(second.offsetX - firstX);
				const float secondInFirstLateral = std::fabs(first.offsetY - secondY);
				const float secondInFirstAlong = std::fabs(first.offsetX - secondX);
				const float currentLateral = secondLateral + firstLateral;
				const float current = currentLateral + currentLateral +
					std::fabs(firstAlong - secondAlong) * ALONG_SPREAD_WEIGHT + secondAlong + firstAlong;
				const float gain = (firstAlong + firstLateral) - (firstInSecondAlong + firstInSecondLateral);
				const float swappedLateral = secondInFirstLateral + firstInSecondLateral;
				const float swapped = swappedLateral + swappedLateral +
					std::fabs(firstInSecondAlong - secondInFirstAlong) * ALONG_SPREAD_WEIGHT + secondInFirstAlong + firstInSecondAlong;
				if (gain >= 0.0f && swapped < gain * SWAP_GAIN + current)
				{
					std::swap(first.offsetX, second.offsetX);
					std::swap(first.offsetY, second.offsetY);
					retry = tries >= 1;
					break;
				}
			}
		}
	}
}

inline void shiftToFront(std::vector<Member>& members, const std::vector<std::size_t>& order, const Params& params)
{
	const Member* front = nullptr;
	float bestX = -FAR_AWAY;
	float bestY = FAR_AWAY;
	for (std::size_t index : order)
	{
		const Member& member = members[index];
		if (member.offsetY >= 0.0f && bestX <= member.offsetX && (member.offsetX != bestX || member.offsetY <= bestY))
		{
			bestX = member.offsetX;
			bestY = member.offsetY;
			front = &member;
		}
	}
	float shiftX = 0.0f;
	float shiftY = 0.0f;
	if (front)
	{
		if (front->width < 2)
			shiftY = 0.0f - front->offsetY;
		else
		{
			shiftY = front->offsetY == 0.0f ? 0.0f : params.columnWidth * EDGE_FRACTION - front->offsetY;
			shiftX = (0.0f - front->offsetX) - params.rowDepth * EDGE_FRACTION;
		}
	}
	for (std::size_t index : order)
	{
		members[index].offsetY += shiftY;
		members[index].offsetX += shiftX;
	}
}

inline bool layout(std::vector<Member>& members, const Params& params, float startX, float startY, float endX, float endY)
{
	if (members.empty() || params.columns <= 0)
		return false;
	std::vector<float> distance(members.size());
	std::vector<std::size_t> order(members.size());
	for (std::size_t index = 0; index < members.size(); ++index)
	{
		const float dx = members[index].x - endX;
		const float dy = members[index].y - endY;
		distance[index] = dx * dx + dy * dy;
		order[index] = index;
		members[index].placed = false;
	}
	std::stable_sort(order.begin(), order.end(), [&](std::size_t lhs, std::size_t rhs) { return distance[lhs] < distance[rhs]; });

	const int rowCap = std::min(std::max(params.columns * 2, MIN_ROW_UNITS), MAX_ROW_UNITS);
	const int capacity = params.columns * SQUAD_UNITS_PER_COLUMN;
	int units = 0;
	for (const Member& member : members)
		units += std::max(1, member.width * member.depth);
	int squadCount = (units - 1 + capacity) / capacity;
	if (squadCount != 1 && squadCount > MAX_SQUADS)
		squadCount = MAX_SQUADS;
	if (squadCount < 1)
		return false;

	std::vector<Squad> squads(squadCount);
	int next = 0;
	for (int priority = 0; priority < PRIORITY_COUNT; ++priority)
	{
		for (std::size_t index : order)
		{
			const Member& member = members[index];
			if (!member.hasLocomotor || member.priority != priority)
				continue;
			if (static_cast<int>(squads[next].members.size()) < MAX_SQUAD_MEMBERS)
				squads[next].members.push_back(index);
			if (++next >= squadCount)
				next = 0;
		}
	}

	float leftStack = 0.0f;
	float rightStack = 0.0f;
	for (int index = 0; index < squadCount; ++index)
	{
		Squad& squad = squads[index];
		packRows(squad, members, rowCap);
		int depthUnits = 0;
		for (const Row& row : squad.rows)
			depthUnits += row.depthUnits;
		const float depth = static_cast<float>(depthUnits) * params.rowDepth;
		const float width = static_cast<float>(squad.widthUnits) * params.columnWidth;
		float squadX = 0.0f;
		float squadY = 0.0f;
		if ((index & 1) == 0)
		{
			squadX = leftStack;
			squadY = (0.0f - width) - params.squadSpacing * 0.5f;
			leftStack = depth + leftStack + params.squadSpacing;
		}
		else
		{
			squadX = rightStack;
			squadY = params.squadSpacing * 0.5f;
			rightStack = params.squadSpacing + depth + rightStack;
		}
		if (squadCount == 1)
			squadY = width * -0.5f;
		placeSquad(squad, members, params, squadX, squadY);
	}

	float headingX = 0.0f;
	float headingY = 0.0f;
	heading(startX, startY, endX, endY, headingX, headingY);
	swapTowardPositions(members, order, params, startX, startY, headingX, headingY);
	shiftToFront(members, order, params);
	return true;
}

inline void toWorld(float headingX, float headingY, float along, float lateral, float& x, float& y)
{
	x = along * headingX - lateral * headingY;
	y = along * headingY + lateral * headingX;
}
}
