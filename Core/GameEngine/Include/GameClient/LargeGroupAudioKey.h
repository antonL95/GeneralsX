#pragma once

#include <cstdint>
#include <unordered_map>
#include <vector>

template <class Text, class Equal>
std::int32_t matchedKeyIndex(const std::vector<Text>& keys, const std::vector<Text>& patterns, const Equal& equal)
{
	for (std::size_t k = 0; k < keys.size(); ++k)
	{
		for (const Text& pattern : patterns)
		{
			if (equal(keys[k], pattern))
				return static_cast<std::int32_t>(k);
		}
	}
	return -1;
}

inline bool anyKeyMatched(const std::int32_t* row, std::size_t first, std::size_t end)
{
	for (std::size_t column = first; column < end; ++column)
	{
		if (row[column] >= 0)
			return true;
	}
	return false;
}

template <class Text, class Equal>
class LargeGroupAudioKeyMemo
{
public:
	void reset(std::vector<const std::vector<Text>*> soundPatterns)
	{
		m_patterns = std::move(soundPatterns);
		m_rows.clear();
	}

	void clear()
	{
		m_patterns.clear();
		m_rows.clear();
	}

	bool ready() const { return !m_patterns.empty(); }

	const std::int32_t* row(const void* owner, const std::vector<Text>& keys)
	{
		auto [it, inserted] = m_rows.try_emplace(owner);
		if (inserted)
		{
			it->second.reserve(m_patterns.size());
			for (const std::vector<Text>* patterns : m_patterns)
				it->second.push_back(matchedKeyIndex(keys, *patterns, m_equal));
		}
		return it->second.data();
	}

private:
	std::vector<const std::vector<Text>*> m_patterns;
	std::unordered_map<const void*, std::vector<std::int32_t>> m_rows;
	Equal m_equal;
};
