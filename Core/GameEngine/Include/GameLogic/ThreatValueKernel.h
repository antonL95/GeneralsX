#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ThreatValueKernel
{
inline bool inRange(int radius, int dx, int dy)
{
	return dx >= -radius && dx <= radius && dy >= -radius && dy <= radius;
}

inline std::size_t index(int radius, int dx, int dy)
{
	const std::size_t side = static_cast<std::size_t>(2 * radius + 1);
	return static_cast<std::size_t>(dy + radius) * side + static_cast<std::size_t>(dx + radius);
}

class Cache
{
public:
	static constexpr int kMaxRadius = 64;
	static constexpr std::size_t kMaxKeys = 128;

	template <class Weight>
	const std::uint32_t* find(int radius, std::uint32_t value, Weight&& weight)
	{
		if (radius < 0 || radius > kMaxRadius)
			return nullptr;
		if (m_last < m_entries.size() && m_entries[m_last].radius == radius && m_entries[m_last].value == value)
			return m_entries[m_last].weights.data();
		for (std::size_t i = 0; i < m_entries.size(); ++i)
		{
			if (m_entries[i].radius == radius && m_entries[i].value == value)
			{
				m_last = i;
				return m_entries[i].weights.data();
			}
		}
		if (m_entries.size() >= kMaxKeys)
			return nullptr;
		Entry entry;
		entry.radius = radius;
		entry.value = value;
		const std::size_t side = static_cast<std::size_t>(2 * radius + 1);
		entry.weights.resize(side * side);
		for (int dy = -radius; dy <= radius; ++dy)
			for (int dx = -radius; dx <= radius; ++dx)
				entry.weights[index(radius, dx, dy)] = weight(dx, dy);
		m_entries.push_back(std::move(entry));
		m_last = m_entries.size() - 1;
		return m_entries[m_last].weights.data();
	}

	std::size_t size() const
	{
		return m_entries.size();
	}

private:
	struct Entry
	{
		int radius = 0;
		std::uint32_t value = 0;
		std::vector<std::uint32_t> weights;
	};

	std::vector<Entry> m_entries;
	std::size_t m_last = 0;
};
}
