#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <span>
#include <utility>
#include <vector>

namespace Render
{

template <class Key, class State, class Hash = std::hash<Key>>
class FirstSeenTable
{
public:
	struct Entry
	{
		Key key;
		State state;
		std::uint32_t members = 0;
	};

	Entry *Find(const Key &key)
	{
		if (m_slots.empty())
			return nullptr;
		const std::uint32_t found = m_slots[Slot(key)];
		if (!found)
			return nullptr;
		Entry &entry = m_entries[found - 1];
		++entry.members;
		return &entry;
	}

	Entry &Recycle(const Key &key)
	{
		if ((m_size + 1) * 2 > m_slots.size())
			Grow();
		if (m_size == m_entries.size())
			m_entries.emplace_back();
		Entry &entry = m_entries[m_size];
		entry.key = key;
		entry.members = 1;
		m_slots[Slot(key)] = static_cast<std::uint32_t>(++m_size);
		return entry;
	}

	Entry &Insert(const Key &key, State state)
	{
		Entry &entry = Recycle(key);
		entry.state = std::move(state);
		return entry;
	}

	void Clear()
	{
		m_size = 0;
		std::fill(m_slots.begin(), m_slots.end(), 0u);
	}

	std::size_t Size() const { return m_size; }
	const Entry &operator[](std::size_t index) const { return m_entries[index]; }

private:
	std::size_t Slot(const Key &key) const
	{
		const std::size_t mask = m_slots.size() - 1;
		std::size_t slot = static_cast<std::size_t>((static_cast<std::uint64_t>(Hash{}(key)) * 0x9E3779B97F4A7C15ull) >> 32) & mask;
		while (m_slots[slot] && !(m_entries[m_slots[slot] - 1].key == key))
			slot = (slot + 1) & mask;
		return slot;
	}

	void Grow()
	{
		m_slots.assign(m_slots.empty() ? 64 : m_slots.size() * 2, 0u);
		for (std::size_t index = 0; index < m_size; ++index)
			m_slots[Slot(m_entries[index].key)] = static_cast<std::uint32_t>(index + 1);
	}

	std::deque<Entry> m_entries;
	std::vector<std::uint32_t> m_slots;
	std::size_t m_size = 0;
};

struct WordHash
{
	template <class Word>
	std::size_t operator()(const std::vector<Word> &words) const
	{
		std::uint64_t hash = 1469598103934665603ull;
		for (const Word word : words)
			hash = (hash ^ word) * 1099511628211ull;
		return static_cast<std::size_t>(hash);
	}
};

class BlockIds
{
public:
	std::uint32_t Id(std::span<const std::uint32_t> words)
	{
		if (m_last < m_blocks.Size() && std::ranges::equal(m_blocks[m_last].key, words))
			return m_last;
		m_key.assign(words.begin(), words.end());
		if (const auto *entry = m_blocks.Find(m_key))
			m_last = entry->state;
		else
			m_last = m_blocks.Insert(m_key, static_cast<std::uint32_t>(m_blocks.Size())).state;
		return m_last;
	}

	void Clear() { m_blocks.Clear(); }
	std::size_t Size() const { return m_blocks.Size(); }

private:
	FirstSeenTable<std::vector<std::uint32_t>, std::uint32_t, WordHash> m_blocks;
	std::vector<std::uint32_t> m_key;
	std::uint32_t m_last = 0;
};

}
