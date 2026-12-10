#pragma once

#include <cstdint>
#include <vector>

struct CellBox
{
	int minX = 0;
	int minY = 0;
	int maxX = -1;
	int maxY = -1;
};

class VersionGrid
{
public:
	void reset(int cellsX, int cellsY);
	std::uint32_t serial() const { return m_serial; }
	void bumpCell(int x, int y);
	bool unchangedSince(const CellBox &box, std::uint32_t since) const;

private:
	std::vector<std::uint32_t> m_cells;
	int m_cellsX = 0;
	int m_cellsY = 0;
	std::uint32_t m_serial = 0;
	std::uint32_t m_resetSerial = 0;
};
