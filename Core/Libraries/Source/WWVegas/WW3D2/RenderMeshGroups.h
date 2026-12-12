#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <unordered_map>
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
		const auto found = m_index.find(key);
		if (found == m_index.end())
			return nullptr;
		Entry &entry = m_entries[found->second];
		++entry.members;
		return &entry;
	}

	Entry &Insert(const Key &key, State state)
	{
		m_index.emplace(key, m_entries.size());
		m_entries.push_back({key, std::move(state), 1});
		return m_entries.back();
	}

	void Clear()
	{
		m_index.clear();
		m_entries.clear();
	}

	std::size_t Size() const { return m_entries.size(); }
	const Entry &operator[](std::size_t index) const { return m_entries[index]; }

private:
	std::deque<Entry> m_entries;
	std::unordered_map<Key, std::size_t, Hash> m_index;
};

struct WordHash
{
	std::size_t operator()(const std::vector<std::uint64_t> &words) const
	{
		std::uint64_t hash = 1469598103934665603ull;
		for (const std::uint64_t word : words)
			hash = (hash ^ word) * 1099511628211ull;
		return static_cast<std::size_t>(hash);
	}
};

}
