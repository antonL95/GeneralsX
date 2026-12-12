#pragma once

#include "Common/Snapshot.h"
#include "GameLogic/TerrainSampleChanges.h"
#include "Lib/BaseType.h"

#include <vector>

class TerrainHeightField : public Snapshot
{
public:
	void clear();
	void assign(Int width, Int height, Int border, Real heightScale, UnsignedInt sampleBytes, const UnsignedShort *samples,
		Int sampleCount, std::vector<UnsignedByte> cliffCells);
	void setSamples(const UnsignedShort *samples, Int sampleCount);
	Bool takeLoadedFromSave();

	Bool isLoaded() const { return !m_samples.empty(); }
	Int getXExtent() const { return m_width; }
	Int getYExtent() const { return m_height; }
	Int getBorderSize() const { return m_border; }
	Real getHeightScale() const { return m_heightScale; }
	Real getMaxHeight() const { return m_maxHeight; }
	Real toWorldHeight(Real sample) const { return sample * m_heightScale; }

	UnsignedShort getHeight(Int xIndex, Int yIndex) const;
	void setRawHeight(Int xIndex, Int yIndex, Int height);

	Real getHeightMapHeight(Real x, Real y, Coord3D *normal) const;
	UnsignedInt64 revision() const { return m_changes.revision(); }
	Bool changedNear(Real x, Real y, UnsignedInt64 since) const;
	Bool isClearLineOfSight(const Coord3D &pos, const Coord3D &posOther) const;
	Real getMaxCellHeight(Real x, Real y) const;
	Bool isCliffCell(Real x, Real y) const;

protected:
	virtual void crc(Xfer *xfer) override;
	virtual void xfer(Xfer *xfer) override;
	virtual void loadPostProcess() override;

private:
	UnsignedShort getClipHeight(Int x, Int y) const;
	Bool getCliffState(Int xIndex, Int yIndex) const;

	std::vector<UnsignedShort> m_samples;
	std::vector<UnsignedByte> m_cliffCells;
	TerrainSampleChanges m_changes;
	Int m_width = 0;
	Int m_height = 0;
	Int m_border = 0;
	Real m_heightScale = 0.0f;
	UnsignedInt m_sampleBytes = 1;
	Real m_maxHeight = 0.0f;
	Bool m_loadedFromSave = FALSE;
};
