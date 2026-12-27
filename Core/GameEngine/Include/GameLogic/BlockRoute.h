#pragma once

#include "GameLogic/RouteGrid.h"

#include <bitset>
#include <limits>
#include <vector>

namespace BlockRoute
{
inline constexpr int kPinchedEntry = 20;
inline constexpr int kNoPopLimit = std::numeric_limits<int>::max();
inline constexpr int kFiringCellPopLimit = 256;

struct Listed
{
	RouteGrid::Cell cell;
	int cost;
};

class Search
{
public:
	template<class Map>
	const std::vector<RouteGrid::Cell>& find(const Map& map, RouteGrid::Cell start, RouteGrid::Cell ordered,
		RouteGrid::Cell end, int popLimit = kNoPopLimit)
	{
		m_chain.clear();
		m_listed.clear();
		if (RouteGrid::inBounds(map, start) && (RouteGrid::solid(map, ordered) || !reach(map, start, ordered, popLimit)))
			reach(map, start, end, popLimit);
		collectBlocks(start, end);
		return m_blocks;
	}

	const std::vector<Listed>& listed() const { return m_listed; }

private:
	static constexpr int kSize = RouteGrid::BlockSize;
	static constexpr int kCells = kSize * kSize;
	static constexpr int kNoCell = -1;

	using Part = std::bitset<kCells>;

	struct Node
	{
		std::uint32_t search;
		int cost;
		int parent;
	};

	struct Open
	{
		int total;
		int order;
		int cell;

		bool operator<(const Open& other) const
		{
			return total != other.total ? total > other.total : order > other.order;
		}
	};

	struct Label
	{
		std::uint32_t search;
		std::uint8_t part;
	};

	struct Side
	{
		int x;
		int y;
	};

	static int local(RouteGrid::Cell cell) { return cell.y % kSize * kSize + cell.x % kSize; }
	int indexOf(RouteGrid::Cell cell) const { return cell.y * m_width + cell.x; }
	RouteGrid::Cell cellAt(int index) const { return {index % m_width, index / m_width}; }

	template<class Map>
	void prepare(const Map& map)
	{
		m_width = map.width();
		m_nodes.resize(static_cast<std::size_t>(map.width()) * map.height());
		m_labels.resize(m_nodes.size());
		if (++m_search == 0)
		{
			std::fill(m_labels.begin(), m_labels.end(), Label{});
			std::fill(m_nodes.begin(), m_nodes.end(), Node{});
			m_search = 1;
		}
		m_open.clear();
		m_listed.clear();
		m_order = 0;
	}

	template<class Map>
	bool isListed(const Map& map, RouteGrid::Cell cell) const
	{
		return RouteGrid::inBounds(map, cell) && m_nodes[indexOf(cell)].search == m_search;
	}

	void push(int total, RouteGrid::Cell cell)
	{
		m_open.push_back({total, m_order++, indexOf(cell)});
		std::push_heap(m_open.begin(), m_open.end());
	}

	template<class Map, class Take>
	static void flood(const Map& map, RouteGrid::Cell from, Take take)
	{
		const RouteGrid::Cell block = RouteGrid::blockOf(from);
		Part seen;
		seen.set(local(from));
		take(from);
		RouteGrid::Cell todo[kCells];
		int count = 0;
		todo[count++] = from;
		while (count > 0)
		{
			const RouteGrid::Cell here = todo[--count];
			for (int dx = -1; dx <= 1; ++dx)
				for (int dy = -1; dy <= 1; ++dy)
				{
					const RouteGrid::Cell near{here.x + dx, here.y + dy};
					if (RouteGrid::solid(map, near) || RouteGrid::blockOf(near) != block || seen.test(local(near)))
						continue;
					seen.set(local(near));
					take(near);
					todo[count++] = near;
				}
		}
	}

	template<class Map>
	int partOf(const Map& map, RouteGrid::Cell cell)
	{
		const Label& known = m_labels[indexOf(cell)];
		if (known.search != m_search)
		{
			const auto name = static_cast<std::uint8_t>(local(cell));
			flood(map, cell, [&](RouteGrid::Cell reached) { m_labels[indexOf(reached)] = {m_search, name}; });
		}
		return m_labels[indexOf(cell)].part;
	}

	template<class Map>
	bool reach(const Map& map, RouteGrid::Cell start, RouteGrid::Cell goal, int popLimit)
	{
		prepare(map);
		const RouteGrid::Cell goalBlock = RouteGrid::blockOf(goal);
		m_nodes[indexOf(start)] = {m_search, 0, kNoCell};
		push(RouteGrid::distance(start, goal), start);
		for (int popped = 0; popped < popLimit && !m_open.empty(); ++popped)
		{
			std::pop_heap(m_open.begin(), m_open.end());
			const int at = m_open.back().cell;
			m_open.pop_back();
			const RouteGrid::Cell here = cellAt(at);
			if (RouteGrid::blockOf(here) == goalBlock)
			{
				for (int link = at; link != kNoCell; link = m_nodes[link].parent)
					m_chain.push_back(cellAt(link));
				std::reverse(m_chain.begin(), m_chain.end());
				return true;
			}
			expand(map, here, goal);
		}
		return false;
	}

	template<class Map>
	void expand(const Map& map, RouteGrid::Cell here, RouteGrid::Cell goal)
	{
		constexpr Side sides[] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
		const RouteGrid::Cell block = RouteGrid::blockOf(here);
		const bool fromSolid = RouteGrid::solid(map, here);
		Part around;
		if (fromSolid)
			flood(map, here, [&](RouteGrid::Cell reached) { around.set(local(reached)); });
		const int own = fromSolid ? 0 : partOf(map, here);
		for (const Side& side : sides)
		{
			if ((side.x < 0 && block.x == 0) || (side.y < 0 && block.y == 0))
				continue;
			Part done;
			for (int number = 1; number < kSize; ++number)
			{
				const int offset = kSize / 2 + (number % 2 ? -(number / 2) : number / 2);
				const RouteGrid::Cell inside{block.x * kSize + (side.x ? (side.x > 0 ? kSize - 1 : 0) : offset),
					block.y * kSize + (side.y ? (side.y > 0 ? kSize - 1 : 0) : offset)};
				const RouteGrid::Cell across{inside.x + side.x, inside.y + side.y};
				const bool walled = RouteGrid::solid(map, across);
				if (!walled && done.test(partOf(map, across)))
					continue;
				if (isListed(map, inside) || isListed(map, across))
				{
					if (inside != here && !walled)
						done.set(partOf(map, across));
					continue;
				}
				if (walled || RouteGrid::solid(map, inside) ||
					!(fromSolid ? around.test(local(inside)) : partOf(map, inside) == own))
					continue;
				const bool tight = RouteGrid::pinched(map, across) || RouteGrid::pinched(map, inside);
				const int cost = m_nodes[indexOf(here)].cost + RouteGrid::distance(across, here) +
					(tight ? kPinchedEntry : 0);
				m_nodes[indexOf(inside)].search = m_search;
				m_nodes[indexOf(across)] = {m_search, cost, indexOf(here)};
				m_listed.push_back({across, cost});
				push(cost + RouteGrid::distance(across, goal), across);
				if (!tight)
					done.set(partOf(map, across));
			}
		}
	}

	void collectBlocks(RouteGrid::Cell start, RouteGrid::Cell end)
	{
		const RouteGrid::Cell last = RouteGrid::blockOf(end);
		m_blocks.clear();
		for (const RouteGrid::Cell& cell : m_chain)
		{
			const RouteGrid::Cell block = RouteGrid::blockOf(cell);
			if (m_blocks.empty() || m_blocks.back() != block)
				m_blocks.push_back(block);
		}
		std::erase(m_blocks, last);
		m_blocks.push_back(last);
		const RouteGrid::Cell home = RouteGrid::blockOf(start);
		if (std::find(m_blocks.begin(), m_blocks.end(), home) == m_blocks.end())
			m_blocks.insert(m_blocks.begin(), home);
	}

	std::vector<Node> m_nodes;
	std::vector<Label> m_labels;
	std::vector<Open> m_open;
	std::vector<Listed> m_listed;
	std::vector<RouteGrid::Cell> m_chain;
	std::vector<RouteGrid::Cell> m_blocks;
	int m_width = 0;
	int m_order = 0;
	std::uint32_t m_search = 0;
};
}
