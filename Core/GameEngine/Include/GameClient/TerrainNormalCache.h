#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <vector>

template<class Normal>
class TerrainNormalCache
{
public:
	template<class Field>
	const Normal &at(std::size_t slot, float x, float y, const Field &field)
	{
		if (slot >= m_entries.size())
			m_entries.resize(slot + 1);
		Entry &entry = m_entries[slot];
		const std::uint64_t position = static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(x)) << 32 |
			std::bit_cast<std::uint32_t>(y);
		const std::uint64_t revision = field.revision();
		if (entry.revision == 0 || entry.position != position ||
			(entry.revision != revision && field.changedNear(x, y, entry.revision)))
		{
			entry.position = position;
			field.getHeightMapHeight(x, y, &entry.normal);
			++m_computed;
		}
		entry.revision = revision;
		return entry.normal;
	}

	std::size_t takeComputed()
	{
		const std::size_t computed = m_computed;
		m_computed = 0;
		return computed;
	}

private:
	struct Entry
	{
		std::uint64_t position = 0;
		std::uint64_t revision = 0;
		Normal normal{};
	};

	std::vector<Entry> m_entries;
	std::size_t m_computed = 0;
};
