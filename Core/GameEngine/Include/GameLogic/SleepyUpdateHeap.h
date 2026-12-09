#pragma once

#include <cstdint>
#include <vector>

struct SleepyUpdateKey
{
	std::uint32_t priority;
	std::uint32_t object;
	std::uint32_t tag;
};

template <class Item, class Hooks>
class SleepyUpdateHeap
{
public:
	struct Entry
	{
		SleepyUpdateKey key;
		Item item;
	};

	void setTieBreak(bool tieBreak) { m_tieBreak = tieBreak; }

	std::size_t size() const { return m_entries.size(); }
	bool empty() const { return m_entries.empty(); }
	void clear() { m_entries.clear(); }
	const std::vector<Entry>& entries() const { return m_entries; }
	Item item(int i) const { return m_entries[i].item; }
	Item top() const { return m_entries.front().item; }
	const SleepyUpdateKey& key(int i) const { return m_entries[i].key; }

	void setPriority(int i, std::uint32_t priority) { m_entries[i].key.priority = priority; }

	void append(Item item, const SleepyUpdateKey& key)
	{
		m_entries.push_back(Entry{key, item});
		Hooks::setIndex(item, static_cast<int>(m_entries.size()) - 1);
	}

	void push(Item item, const SleepyUpdateKey& key)
	{
		append(item, key);
		siftUp(static_cast<int>(m_entries.size()) - 1);
	}

	void popTop()
	{
		const int sz = static_cast<int>(m_entries.size());
		Hooks::setIndex(m_entries[0].item, -1);
		if (sz > 1)
		{
			m_entries[0] = m_entries[sz - 1];
			Hooks::setIndex(m_entries[0].item, 0);
			m_entries.pop_back();
			siftDown(0);
		}
		else
		{
			m_entries.pop_back();
		}
	}

	void erase(int i)
	{
		Hooks::setIndex(m_entries[i].item, -1);
		const int last = static_cast<int>(m_entries.size()) - 1;
		if (i < last)
		{
			m_entries[i] = m_entries[last];
			Hooks::setIndex(m_entries[i].item, i);
			m_entries.pop_back();
			rebalance(i);
		}
		else
		{
			m_entries.pop_back();
		}
	}

	void rebalance(int i) { siftDown(siftUp(i)); }

	void remake()
	{
		int parent = static_cast<int>(m_entries.size()) / 2;
		while (true)
		{
			if (parent < static_cast<int>(m_entries.size()))
				siftDown(parent);
			if (parent == 0)
				break;
			--parent;
		}
	}

	bool lower(const SleepyUpdateKey& a, const SleepyUpdateKey& b) const
	{
		if (a.priority == b.priority && m_tieBreak)
		{
			if (a.object != b.object)
				return a.object > b.object;
			return a.tag > b.tag;
		}
		return a.priority > b.priority;
	}

	int siftUp(int i)
	{
		Entry moving = m_entries[i];
		int parent = ((i + 1) >> 1) - 1;
		while (parent >= 0 && lower(m_entries[parent].key, moving.key))
		{
			m_entries[i] = m_entries[parent];
			Hooks::setIndex(m_entries[i].item, i);
			Hooks::moved();
			i = parent;
			parent = ((parent + 1) >> 1) - 1;
		}
		m_entries[i] = moving;
		Hooks::setIndex(moving.item, i);
		return i;
	}

	int siftDown(int i)
	{
		Entry* base = m_entries.data();
		const int sz = static_cast<int>(m_entries.size());
		Entry moving = base[i];
		int child = (i << 1) + 1;
		while (child < sz)
		{
			if (child < sz - 1 && lower(base[child].key, base[child + 1].key))
				++child;
			if (!lower(moving.key, base[child].key))
				break;
			base[i] = base[child];
			Hooks::setIndex(base[i].item, i);
			Hooks::moved();
			i = child;
			child = (i << 1) + 1;
		}
		base[i] = moving;
		Hooks::setIndex(moving.item, i);
		return i;
	}

private:
	std::vector<Entry> m_entries;
	bool m_tieBreak = true;
};
