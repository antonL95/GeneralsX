#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

class PartitionGatherPlan
{
public:
	void clear(int cellCount, std::uint32_t moduleCount)
	{
		for (int cell : m_touchedCells)
			m_leftHead[cell] = kNone;
		for (const Entry &entry : m_entries)
		{
			m_firstUpdate[entry.module] = kNone;
			m_lastUpdate[entry.module] = kNone;
		}
		m_touchedCells.clear();
		m_entries.clear();
		m_oldCells.clear();
		m_left.clear();
		if (m_leftHead.size() != static_cast<std::size_t>(cellCount))
			m_leftHead.assign(cellCount, kNone);
		if (m_firstUpdate.size() < moduleCount)
		{
			m_firstUpdate.resize(moduleCount, kNone);
			m_lastUpdate.resize(moduleCount, kNone);
		}
	}

	template <typename Cells>
	void addEntry(std::uint32_t module, bool updates, bool collides, const Cells &oldCells)
	{
		const int index = static_cast<int>(m_entries.size());
		const int begin = static_cast<int>(m_oldCells.size());
		if (module >= m_firstUpdate.size())
		{
			m_firstUpdate.resize(module + 1, kNone);
			m_lastUpdate.resize(module + 1, kNone);
		}
		if (updates)
		{
			for (int cell : oldCells)
			{
				m_oldCells.push_back(cell);
				if (m_leftHead[cell] == kNone)
					m_touchedCells.push_back(cell);
				m_left.push_back(Left{index, module, m_leftHead[cell]});
				m_leftHead[cell] = static_cast<int>(m_left.size()) - 1;
			}
			if (m_lastUpdate[module] == kNone)
				m_firstUpdate[module] = index;
			else
				m_entries[m_lastUpdate[module]].nextUpdate = index;
			m_lastUpdate[module] = index;
		}
		m_entries.push_back(Entry{module, begin, static_cast<int>(m_oldCells.size()), kNone, collides});
	}

	std::size_t size() const { return m_entries.size(); }
	std::uint32_t module(std::size_t k) const { return m_entries[k].module; }
	bool collides(std::size_t k) const { return m_entries[k].collides; }

	template <typename Residents, typename Visit>
	void forEachPartner(std::size_t k, std::span<const int> finalCells, Residents &&residents, Visit &&visit) const
	{
		const int now = static_cast<int>(k);
		const std::uint32_t self = m_entries[k].module;
		const int later = firstUpdateAfter(self, now);
		const std::span<const int> cells = later == kNone ? finalCells
			: std::span<const int>(m_oldCells.data() + m_entries[later].oldBegin, m_oldCells.data() + m_entries[later].oldEnd);
		for (int cell : cells)
		{
			residents(cell, [&](std::uint32_t other)
			{
				if (other != self && firstUpdateAfter(other, now) == kNone)
					visit(other);
			});
			for (int node = m_leftHead[cell]; node != kNone; node = m_left[node].next)
			{
				const Left &left = m_left[node];
				if (left.module != self && left.entry > now && firstUpdateAfter(left.module, now) == left.entry)
					visit(left.module);
			}
		}
	}

private:
	static constexpr int kNone = -1;

	struct Entry
	{
		std::uint32_t module;
		int oldBegin;
		int oldEnd;
		int nextUpdate;
		bool collides;
	};

	struct Left
	{
		int entry;
		std::uint32_t module;
		int next;
	};

	int firstUpdateAfter(std::uint32_t module, int k) const
	{
		if (module >= m_firstUpdate.size())
			return kNone;
		int entry = m_firstUpdate[module];
		while (entry != kNone && entry <= k)
			entry = m_entries[entry].nextUpdate;
		return entry;
	}

	std::vector<Entry> m_entries;
	std::vector<int> m_oldCells;
	std::vector<Left> m_left;
	std::vector<int> m_leftHead;
	std::vector<int> m_touchedCells;
	std::vector<int> m_firstUpdate;
	std::vector<int> m_lastUpdate;
};
