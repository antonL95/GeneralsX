#include "PreRTS.h"

#include "GameLogic/TerrainWaterGrid.h"

void TerrainWaterGrid::setTransform(Real angle, Real x, Real y, Real z)
{
	m_gridDirectionX = Vector2(1.0f, 0.0f);

	m_gridOrigin.X = x;
	m_gridOrigin.Y = y;

	Matrix3D xform(1);
	xform.Rotate_Z(angle);

	m_gridDirectionX.X = xform.Get_X_Vector().X;
	m_gridDirectionX.Y = xform.Get_X_Vector().Y;

	m_gridDirectionY.X = xform.Get_Y_Vector().X;
	m_gridDirectionY.Y = xform.Get_Y_Vector().Y;

	xform.Set_Translation(Vector3(x, y, z));
	m_transform = xform;
}

void TerrainWaterGrid::setResolution(Real gridCellsX, Real gridCellsY, Real cellSize)
{
	m_gridCellSize = cellSize;
	m_gridCellsX = gridCellsX;
	m_gridCellsY = gridCellsY;
}

void TerrainWaterGrid::getResolution(Real *gridCellsX, Real *gridCellsY, Real *cellSize) const
{
	if (gridCellsX)
		*gridCellsX = m_gridCellsX;
	if (gridCellsY)
		*gridCellsY = m_gridCellsY;
	if (cellSize)
		*cellSize = m_gridCellSize;
}

Bool TerrainWaterGrid::worldToGridSpace(Real worldX, Real worldY, Real &gridX, Real &gridY) const
{
	Real dx, dy;
	Real ooGridCellSize = 1.0f / m_gridCellSize;

	dx = worldX - m_gridOrigin.X;
	dy = worldY - m_gridOrigin.Y;
	gridX = ooGridCellSize * (dx * m_gridDirectionX.X + dy * m_gridDirectionX.Y);
	gridY = ooGridCellSize * (dx * m_gridDirectionY.X + dy * m_gridDirectionY.Y);

	if (gridX < 0)
		return FALSE;
	if (gridX > m_gridCellsX - 1)
		return FALSE;
	if (gridY < 0)
		return FALSE;
	if (gridY > m_gridCellsY - 1)
		return FALSE;

	return TRUE;
}

Bool TerrainWaterGrid::getHeight(Real worldX, Real worldY, Real *height) const
{
	Real gridX, gridY;
	if (!m_active || !worldToGridSpace(worldX, worldY, gridX, gridY))
		return FALSE;
	*height = 0.0f + m_transform.Get_Z_Translation();
	return TRUE;
}
