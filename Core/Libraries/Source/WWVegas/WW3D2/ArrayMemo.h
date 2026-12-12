#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>

template<std::size_t N, class Value>
class ArrayMemo
{
public:
	using Key = std::array<std::uint32_t, N>;

	template<class Compute>
	const Value &get(const Key &key, Compute &&compute)
	{
		const auto found = m_values.find(key);
		if (found != m_values.end())
		{
			++m_hits;
			return found->second;
		}
		return m_values.emplace(key, compute()).first->second;
	}

	std::size_t hits() const { return m_hits; }
	std::size_t size() const { return m_values.size(); }

private:
	std::map<Key, Value> m_values;
	std::size_t m_hits = 0;
};
