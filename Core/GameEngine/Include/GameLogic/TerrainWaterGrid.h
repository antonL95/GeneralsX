#pragma once

#include "Lib/BaseType.h"
#include "WWMath/matrix3d.h"
#include "WWMath/vector2.h"

class TerrainWaterGrid
{
public:
	void setActive(Bool active) { m_active = active; }
	Bool isActive() const { return m_active; }

	void setTransform(Real angle, Real x, Real y, Real z);
	void setTransform(const Matrix3D &transform) { m_transform = transform; }
	const Matrix3D &getTransform() const { return m_transform; }

	void setResolution(Real gridCellsX, Real gridCellsY, Real cellSize);
	void getResolution(Real *gridCellsX, Real *gridCellsY, Real *cellSize) const;

	Bool getHeight(Real worldX, Real worldY, Real *height) const;

private:
	Bool worldToGridSpace(Real worldX, Real worldY, Real &gridX, Real &gridY) const;

	Bool m_active = FALSE;
	Matrix3D m_transform = Matrix3D(1);
	Vector2 m_gridOrigin = Vector2(0.0f, 0.0f);
	Vector2 m_gridDirectionX = Vector2(1.0f, 0.0f);
	Vector2 m_gridDirectionY = Vector2(1.0f, 0.0f);
	Real m_gridCellSize = 1.0f;
	Int m_gridCellsX = 0;
	Int m_gridCellsY = 0;
};
