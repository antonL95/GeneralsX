#include "PreRTS.h"

#include "GameLogic/TerrainHeightField.h"

#include "Common/GameState.h"
#include "Common/MapObject.h"
#include "Common/Xfer.h"
#include "WWMath/vector3.h"

#include <cstdlib>
#include <utility>

void TerrainHeightField::clear()
{
	m_samples.clear();
	m_cliffCells.clear();
	m_width = 0;
	m_height = 0;
	m_border = 0;
	m_heightScale = 0.0f;
	m_sampleBytes = 1;
	m_maxHeight = 0.0f;
	m_loadedFromSave = FALSE;
	m_changes.resize(0, 0);
}

Bool TerrainHeightField::takeLoadedFromSave()
{
	return std::exchange(m_loadedFromSave, FALSE);
}

void TerrainHeightField::crc(Xfer *xfer)
{
}

void TerrainHeightField::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);

	Int width = m_width;
	Int height = m_height;
	UnsignedInt sampleBytes = m_sampleBytes;
	xfer->xferInt(&width);
	xfer->xferInt(&height);
	xfer->xferUnsignedInt(&sampleBytes);
	if (width != m_width || height != m_height || sampleBytes != m_sampleBytes ||
		m_samples.size() != static_cast<std::size_t>(width) * height)
		throw SC_INVALID_DATA;

	std::vector<UnsignedByte> bytes(m_samples.size() * sampleBytes);
	if (xfer->getXferMode() != XFER_LOAD)
		for (std::size_t i = 0; i < m_samples.size(); ++i)
			for (UnsignedInt b = 0; b < sampleBytes; ++b)
				bytes[i * sampleBytes + b] = static_cast<UnsignedByte>(m_samples[i] >> (8 * b));
	xfer->xferUser(bytes.data(), static_cast<Int>(bytes.size()));
	if (xfer->getXferMode() == XFER_LOAD)
	{
		for (std::size_t i = 0; i < m_samples.size(); ++i)
		{
			UnsignedShort sample = 0;
			for (UnsignedInt b = 0; b < sampleBytes; ++b)
				sample |= static_cast<UnsignedShort>(bytes[i * sampleBytes + b] << (8 * b));
			m_samples[i] = sample;
		}
		m_loadedFromSave = TRUE;
		m_changes.markAll();
	}
}

void TerrainHeightField::loadPostProcess()
{
}

void TerrainHeightField::assign(Int width, Int height, Int border, Real heightScale, UnsignedInt sampleBytes,
	const UnsignedShort *samples, Int sampleCount, std::vector<UnsignedByte> cliffCells)
{
	m_width = width;
	m_height = height;
	m_border = border;
	m_heightScale = heightScale;
	m_sampleBytes = sampleBytes;
	m_cliffCells = std::move(cliffCells);
	m_changes.resize(width, height);
	setSamples(samples, sampleCount);

	Int maxHt = 0;
	for (Int j = 0; j < m_height; j++)
	{
		for (Int i = 0; i < m_width; i++)
		{
			Int cur = getHeight(i, j);
			if (maxHt < cur)
				maxHt = cur;
		}
	}
	m_maxHeight = toWorldHeight(maxHt);
}

void TerrainHeightField::setSamples(const UnsignedShort *samples, Int sampleCount)
{
	if (samples == nullptr || sampleCount <= 0)
	{
		m_samples.clear();
		m_changes.markAll();
		return;
	}
	m_changes.assign(m_samples, samples, static_cast<std::size_t>(sampleCount));
}

UnsignedShort TerrainHeightField::getHeight(Int xIndex, Int yIndex) const
{
	Int ndx = (yIndex * m_width) + xIndex;
	if (ndx >= 0 && ndx < static_cast<Int>(m_samples.size()))
		return m_samples[ndx];
	return 0;
}

void TerrainHeightField::setRawHeight(Int xIndex, Int yIndex, Int height)
{
	Int ndx = (yIndex * m_width) + xIndex;
	if (ndx >= 0 && ndx < static_cast<Int>(m_samples.size()))
		m_changes.set(m_samples, ndx, m_sampleBytes == 2 ? static_cast<UnsignedShort>(height) : static_cast<UnsignedByte>(height));
}

UnsignedShort TerrainHeightField::getClipHeight(Int x, Int y) const
{
	Int xextent = m_width - 1;
	Int yextent = m_height - 1;

	if (x < 0)
		x = 0;
	else if (x > xextent)
		x = xextent;

	if (y < 0)
		y = 0;
	else if (y > yextent)
		y = yextent;

	return m_samples[x + y * m_width];
}

Bool TerrainHeightField::getCliffState(Int xIndex, Int yIndex) const
{
	if (xIndex < 0 || yIndex < 0 || xIndex >= m_width || yIndex >= m_height)
		return false;
	const std::size_t ndx = static_cast<std::size_t>(yIndex) * m_width + xIndex;
	return ndx < m_cliffCells.size() && m_cliffCells[ndx] != 0;
}

Real TerrainHeightField::getHeightMapHeight(Real x, Real y, Coord3D *normal) const
{
	if (!isLoaded())
	{
		if (normal)
		{
			normal->x = 0.0f;
			normal->y = 0.0f;
			normal->z = 1.0f;
		}
		return 0;
	}

	float height;

	const Real MAP_XY_FACTOR_INV = 1.0f / MAP_XY_FACTOR;

	float xdiv = x * MAP_XY_FACTOR_INV;
	float ydiv = y * MAP_XY_FACTOR_INV;

	float ixf = FAST_REAL_FLOOR(xdiv);
	float iyf = FAST_REAL_FLOOR(ydiv);

	float fx = xdiv - ixf;
	float fy = ydiv - iyf;

	Int ix = fast_float2long_round(ixf) + m_border;
	Int iy = fast_float2long_round(iyf) + m_border;
	Int xExtent = m_width;

	if (ix > (xExtent - 3) || iy > (m_height - 3) || iy < 1 || ix < 1)
	{
		if (normal)
		{
			normal->x = 0.0f;
			normal->y = 0.0f;
			normal->z = 1.0f;
		}
		return toWorldHeight(getClipHeight(ix, iy));
	}

	const UnsignedShort *data = m_samples.data();
	int idx = ix + iy * xExtent;
	float p0 = data[idx];
	float p2 = data[idx + xExtent + 1];
	if (fy > fx)
	{
		float p3 = data[idx + xExtent];
		height = toWorldHeight(p3 + (1.0f - fy) * (p0 - p3) + fx * (p2 - p3));
	}
	else
	{
		float p1 = data[idx + 1];
		height = toWorldHeight(p1 + fy * (p2 - p1) + (1.0f - fx) * (p0 - p1));
	}

	if (normal)
	{
		int idx4 = ix + (iy - 1) * xExtent;
		int idx0 = ix + iy * xExtent;
		int idx3 = ix + iy * xExtent + xExtent;
		int idx9 = ix + (iy + 2) * xExtent;
		UnsignedShort d0, d1, d2, d3, d4, d5, d6, d7, d8, d9, d11;
		d0 = data[idx0];
		d1 = data[idx0 + 1];
		d2 = data[idx3 + 1];
		d3 = data[idx3];
		d4 = data[idx4];
		d5 = data[idx4 + 1];
		d6 = data[idx0 + 2];
		d7 = data[idx3 + 2];
		d8 = data[idx9 + 1];
		d9 = data[idx9];
		d11 = data[idx0 - 1];

		Real deltaZ_X0 = d1 - d11;
		Real deltaZ_X1 = d6 - d0;
		Real deltaZ_X2 = d7 - d3;
		Real deltaZ_X3 = d6 - d0;

		Real deltaZ_Y0 = d3 - d4;
		Real deltaZ_Y1 = d2 - d5;
		Real deltaZ_Y2 = d8 - d1;
		Real deltaZ_Y3 = d9 - d0;

		Real deltaZ_X_Left = deltaZ_X0 * (1.0f - fx) + fx * deltaZ_X3;
		Real deltaZ_X_Right = deltaZ_X1 * (1.0f - fx) + fx * deltaZ_X2;
		Real deltaZ_X = deltaZ_X_Left * (1.0 - fy) + fy * deltaZ_X_Right;

		Real deltaZ_Y_Left = deltaZ_Y0 * (1.0f - fx) + fx * deltaZ_Y3;
		Real deltaZ_Y_Right = deltaZ_Y1 * (1.0f - fx) + fx * deltaZ_Y2;
		Real deltaZ_Y = deltaZ_Y_Left * (1.0 - fy) + fy * deltaZ_Y_Right;

		Vector3 l2r, n2f, normalAtTexel;
		l2r.Set(2 * MAP_XY_FACTOR / m_heightScale, 0, deltaZ_X);
		n2f.Set(0, 2 * MAP_XY_FACTOR / m_heightScale, deltaZ_Y);
		Vector3::Normalized_Cross_Product(l2r, n2f, &normalAtTexel);
		normal->x = normalAtTexel.X;
		normal->y = normalAtTexel.Y;
		normal->z = normalAtTexel.Z;
	}

	return height;
}

Bool TerrainHeightField::changedNear(Real x, Real y, UnsignedInt64 since) const
{
	const Real MAP_XY_FACTOR_INV = 1.0f / MAP_XY_FACTOR;
	const Int ix = fast_float2long_round(FAST_REAL_FLOOR(x * MAP_XY_FACTOR_INV)) + m_border;
	const Int iy = fast_float2long_round(FAST_REAL_FLOOR(y * MAP_XY_FACTOR_INV)) + m_border;
	return m_changes.changedSince(ix - 1, iy - 1, ix + 2, iy + 2, since);
}

Bool TerrainHeightField::isClearLineOfSight(const Coord3D &pos, const Coord3D &posOther) const
{
	if (!isLoaded())
		return false;

	const Real MAP_XY_FACTOR_INV = 1.0f / MAP_XY_FACTOR;

	Int borderSize = m_border;
	Int start_x = REAL_TO_INT_FLOOR(pos.x * MAP_XY_FACTOR_INV) + borderSize;
	Int start_y = REAL_TO_INT_FLOOR(pos.y * MAP_XY_FACTOR_INV) + borderSize;
	Int end_x = REAL_TO_INT_FLOOR(posOther.x * MAP_XY_FACTOR_INV) + borderSize;
	Int end_y = REAL_TO_INT_FLOOR(posOther.y * MAP_XY_FACTOR_INV) + borderSize;
	Int delta_x = abs(end_x - start_x);
	Int delta_y = abs(end_y - start_y);
	Int x = start_x;
	Int y = start_y;

	Int xinc1, xinc2;
	if (end_x >= start_x)
	{
		xinc1 = 1;
		xinc2 = 1;
	}
	else
	{
		xinc1 = -1;
		xinc2 = -1;
	}

	Int yinc1, yinc2;
	if (end_y >= start_y)
	{
		yinc1 = 1;
		yinc2 = 1;
	}
	else
	{
		yinc1 = -1;
		yinc2 = -1;
	}

	Int den, num, numadd, numpixels;

	if (delta_x >= delta_y)
	{
		xinc1 = 0;
		yinc2 = 0;
		den = delta_x;
		num = delta_x / 2;
		numadd = delta_y;
		numpixels = delta_x;
	}
	else
	{
		xinc2 = 0;
		yinc1 = 0;
		den = delta_y;
		num = delta_y / 2;
		numadd = delta_x;
		numpixels = delta_y;
	}

	Real nsInv = 1.0f / numpixels;
	Real z = pos.z;
	Real dz = posOther.z - z;
	Real zinc = dz * nsInv;

	Bool result = true;
	const UnsignedShort *data = m_samples.data();
	Int xExtent = m_width;
	Int yExtent = m_height;
	for (Int curpixel = 0; curpixel < numpixels; curpixel++)
	{
		if (x < 0 || y < 0 || x >= xExtent - 1 || y >= yExtent - 1)
			break;

		Int idx = x + y * xExtent;
		float height = data[idx];
		height = MAX(height, (float)data[idx + 1]);
		height = MAX(height, (float)data[idx + xExtent]);
		height = MAX(height, (float)data[idx + xExtent + 1]);
		height = toWorldHeight(height);
		const Real LOS_FUDGE = 0.5f;
		if (height > z + LOS_FUDGE)
		{
			result = false;
			break;
		}

		if (z >= m_maxHeight && zinc > 0.0f)
			break;

		z += zinc;

		num += numadd;
		if (num >= den)
		{
			num -= den;
			x += xinc1;
			y += yinc1;
		}
		x += xinc2;
		y += yinc2;
	}

	return result;
}

Real TerrainHeightField::getMaxCellHeight(Real x, Real y) const
{
	float p0, p1, p2, p3;
	float height;

	if (!isLoaded())
		return 0.0f;

	Int offset = 1;
	Int iX = x / MAP_XY_FACTOR;
	Int iY = y / MAP_XY_FACTOR;
	iX += m_border;
	iY += m_border;
	if (iX < 0)
		iX = 0;
	if (iY < 0)
		iY = 0;
	if (iX >= (m_width - 1))
		iX = m_width - 2;
	if (iY >= (m_height - 1))
		iY = m_height - 2;
	const UnsignedShort *data = m_samples.data();
	p0 = toWorldHeight(data[iX + iY * m_width]);
	p1 = toWorldHeight(data[(iX + offset) + iY * m_width]);
	p2 = toWorldHeight(data[(iX + offset) + (iY + offset) * m_width]);
	p3 = toWorldHeight(data[iX + (iY + offset) * m_width]);

	height = p0;
	height = MAX(height, p1);
	height = MAX(height, p2);
	height = MAX(height, p3);

	return height;
}

Bool TerrainHeightField::isCliffCell(Real x, Real y) const
{
	if (!isLoaded())
		return false;

	Int iX = x / MAP_XY_FACTOR;
	Int iY = y / MAP_XY_FACTOR;
	iX += m_border;
	iY += m_border;
	if (iX < 0)
		iX = 0;
	if (iY < 0)
		iY = 0;
	if (iX >= (m_width - 1))
		iX = m_width - 2;
	if (iY >= (m_height - 1))
		iY = m_height - 2;
	return getCliffState(iX, iY);
}
