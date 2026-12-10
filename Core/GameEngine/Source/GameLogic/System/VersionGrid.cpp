#include "GameLogic/VersionGrid.h"

#include <algorithm>
#include <cstddef>

void VersionGrid::reset(int cellsX, int cellsY)
{
	m_cellsX = std::max(cellsX, 0);
	m_cellsY = std::max(cellsY, 0);
	m_resetSerial = ++m_serial;
	m_cells.assign(static_cast<std::size_t>(m_cellsX) * m_cellsY, m_resetSerial);
}

void VersionGrid::bumpCell(int x, int y)
{
	if (x < 0 || y < 0 || x >= m_cellsX || y >= m_cellsY)
		return;
	m_cells[static_cast<std::size_t>(y) * m_cellsX + x] = ++m_serial;
}

bool VersionGrid::unchangedSince(const CellBox &box, std::uint32_t since) const
{
	if (since < m_resetSerial)
		return false;
	const int maxX = std::min(box.maxX, m_cellsX - 1);
	const int maxY = std::min(box.maxY, m_cellsY - 1);
	for (int y = std::max(box.minY, 0); y <= maxY; ++y)
		for (int x = std::max(box.minX, 0); x <= maxX; ++x)
			if (m_cells[static_cast<std::size_t>(y) * m_cellsX + x] > since)
				return false;
	return true;
}
