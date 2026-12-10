#pragma once

#include "GameLogic/VersionGrid.h"

struct TargetScanKey
{
	std::uint32_t me = 0;
	int cellX = 0;
	int cellY = 0;
	int reach = 0;

	bool operator==(const TargetScanKey &) const = default;
};

class TargetScanSlot
{
public:
	void fill(const TargetScanKey &key, const CellBox &box, std::uint32_t serial)
	{
		m_key = key;
		m_box = box;
		m_serial = serial;
		m_filled = true;
	}

	bool usableFor(const TargetScanKey &key, const VersionGrid &grid) const
	{
		return m_filled && m_key == key && grid.unchangedSince(m_box, m_serial);
	}

private:
	TargetScanKey m_key;
	CellBox m_box;
	std::uint32_t m_serial = 0;
	bool m_filled = false;
};
