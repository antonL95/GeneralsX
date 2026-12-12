#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

class TerrainSampleChanges
{
public:
	static constexpr int BlockSize = 16;

	std::uint64_t revision() const { return m_revision; }
	void markAll() { m_allRevision = ++m_revision; }

	void resize(int width, int height)
	{
		m_width = std::max(width, 0);
		m_height = std::max(height, 0);
		m_columns = (m_width + BlockSize - 1) / BlockSize;
		m_blocks.assign(static_cast<std::size_t>(m_columns) * ((m_height + BlockSize - 1) / BlockSize), 0);
		markAll();
	}

	void assign(std::vector<std::uint16_t> &samples, const std::uint16_t *source, std::size_t count)
	{
		if (samples.size() != count)
		{
			samples.assign(source, source + count);
			markAll();
			return;
		}
		for (std::size_t i = 0; i < count; ++i)
			set(samples, i, source[i]);
	}

	void set(std::vector<std::uint16_t> &samples, std::size_t index, std::uint16_t value)
	{
		if (samples[index] == value)
			return;
		samples[index] = value;
		if (index >= static_cast<std::size_t>(m_width) * m_height)
		{
			markAll();
			return;
		}
		const int x = static_cast<int>(index % m_width);
		const int y = static_cast<int>(index / m_width);
		m_blocks[static_cast<std::size_t>(y / BlockSize) * m_columns + x / BlockSize] = ++m_revision;
	}

	bool changedSince(int x0, int y0, int x1, int y1, std::uint64_t since) const
	{
		if (since >= m_revision)
			return false;
		if (m_allRevision > since || m_blocks.empty())
			return true;
		const int firstX = std::clamp(x0, 0, m_width - 1) / BlockSize;
		const int lastX = std::clamp(x1, 0, m_width - 1) / BlockSize;
		const int firstY = std::clamp(y0, 0, m_height - 1) / BlockSize;
		const int lastY = std::clamp(y1, 0, m_height - 1) / BlockSize;
		for (int y = firstY; y <= lastY; ++y)
			for (int x = firstX; x <= lastX; ++x)
				if (m_blocks[static_cast<std::size_t>(y) * m_columns + x] > since)
					return true;
		return false;
	}

private:
	std::vector<std::uint64_t> m_blocks;
	std::uint64_t m_revision = 1;
	std::uint64_t m_allRevision = 1;
	int m_width = 0;
	int m_height = 0;
	int m_columns = 0;
};
