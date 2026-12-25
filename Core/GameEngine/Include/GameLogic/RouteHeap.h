#pragma once

#include <cstddef>
#include <vector>

class RouteHeap
{
public:
	struct Entry
	{
		int key;
		int cell;
	};

	void clear() { m_entries.clear(); }
	bool empty() const { return m_entries.empty(); }

	void push(Entry entry)
	{
		m_entries.push_back(entry);
		raise(m_entries.size() - 1, entry);
	}

	Entry pop()
	{
		const Entry top = m_entries.front();
		const Entry last = m_entries.back();
		m_entries.pop_back();
		const std::size_t count = m_entries.size();
		if (count == 0)
			return top;
		std::size_t hole = 0;
		for (std::size_t child = 1; child < count; child = 2 * hole + 1)
		{
			if (child + 1 < count && m_entries[child + 1].key <= m_entries[child].key)
				++child;
			m_entries[hole] = m_entries[child];
			hole = child;
		}
		raise(hole, last);
		return top;
	}

private:
	void raise(std::size_t at, Entry entry)
	{
		while (at > 0)
		{
			const std::size_t above = (at - 1) / 2;
			if (entry.key >= m_entries[above].key)
				break;
			m_entries[at] = m_entries[above];
			at = above;
		}
		m_entries[at] = entry;
	}

	std::vector<Entry> m_entries;
};
