/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: W3DTerrainLogic.cpp //////////////////////////////////////////////////////////////////////
// W3D implementation details for logical terrain
// Author: Colin Day, April 2001
///////////////////////////////////////////////////////////////////////////////////////////////////

#include "Common/GameMemory.h"
#include "Common/RetailFileLayers.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameLogic/W3DTerrainLogic.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "Common/PerfTimer.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/GlobalData.h"
#include "Common/Xfer.h"
#include "GameClient/GameClient.h"
#include "GameClient/TerrainVisual.h"

#include "GameClient/MapUtil.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTerrainLogic::W3DTerrainLogic():
m_mapMinZ(0),
m_mapMaxZ(1)
{
	m_mapData = nullptr;
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
W3DTerrainLogic::~W3DTerrainLogic()
{

	// free terrain data

}

//-------------------------------------------------------------------------------------------------
/** Device DEPENDENT implementation init details for logical terrain */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::init()
{

	// enhancing functionality
	TerrainLogic::init();
	m_mapDX = 0;
	m_mapDY = 0;
	m_mapMinZ = 0;
	m_mapMaxZ = 1;

}

//-------------------------------------------------------------------------------------------------
/** Reset */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::reset()
{
	TerrainLogic::reset();
	m_mapDX = 0;
	m_mapDY = 0;
	m_mapMinZ = 0;
	m_mapMaxZ = 1;
	WorldHeightMap::freeListOfMapObjects();
}

//-------------------------------------------------------------------------------------------------
/** newMap */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::newMap( Bool saveGame )
{

	if (TheTerrainRenderObject->prepareRoadsAndBridges())
		addMapBridges();
	TerrainLogic::newMap( saveGame );
}

void W3DTerrainLogic::addMapBridges()
{
	constexpr Real BRIDGE_FLOAT_AMT = 0.25f;
	for (MapObject *pMapObj = MapObject::getFirstMapObject(); pMapObj; pMapObj = pMapObj->getNext()) {
		if (!pMapObj->getFlag(FLAG_BRIDGE_POINT1))
			continue;
		MapObject *pMapObj2 = pMapObj->getNext();
		if (!pMapObj2 || !pMapObj2->getFlag(FLAG_BRIDGE_POINT2)) {
			DEBUG_LOG(("Missing second bridge point.  Ignoring first."));
		}
		if (pMapObj2 == nullptr)
			break;
		if (!pMapObj2->getFlag(FLAG_BRIDGE_POINT2))
			continue;
		Vector3 from(pMapObj->getLocation()->x, pMapObj->getLocation()->y, 0);
		from.Z = m_heightField.getHeightMapHeight(from.X, from.Y, nullptr) + BRIDGE_FLOAT_AMT;
		Vector3 to(pMapObj2->getLocation()->x, pMapObj2->getLocation()->y, 0);
		to.Z = m_heightField.getHeightMapHeight(to.X, to.Y, nullptr) + BRIDGE_FLOAT_AMT;
		BridgeInfo info;
		if (TheTerrainRenderObject->addBridge(from, to, pMapObj->getName(), &info))
			addBridgeToLogic(&info, pMapObj->getProperties(), pMapObj->getName());
		pMapObj = pMapObj2;
	}
	updateBridgeDamageStates();
}

//-------------------------------------------------------------------------------------------------
/** Update */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::update()
{
	TerrainLogic::update();
}

//-------------------------------------------------------------------------------------------------
/** Device DEPENDENT implementation for load details of logical terrain.
Note - if query is true, we are  */
//-------------------------------------------------------------------------------------------------
Bool W3DTerrainLogic::loadMap( AsciiString filename , Bool query )
{
	if(!TheMapCache)
		return FALSE;

	WorldHeightMap *terrainHeightMap;				///< holds raw heightmap data samples

	CachedFileInputStream fileStrm;
	if ( !fileStrm.open(filename) )
	{
		return FALSE;
	}

	ChunkInputStream *pStrm = &fileStrm;

	// allocate new height map data to read from file
	// this will be a dummy object only containing logical map data
	terrainHeightMap = NEW WorldHeightMap(pStrm, true, false, !query);

	if (terrainHeightMap)
	{
		//copy loaded data
		// Get the whole map, because we don't know which boundary is active yet
		m_mapDX=terrainHeightMap->getXExtent();
		m_mapDY=terrainHeightMap->getYExtent();

		// now, get all the boundaries, and set the current active boundary to boundary 0.
		m_boundaries = terrainHeightMap->getAllBoundaries();
		m_activeBoundary = 0;

		if (!query && RetailFileLayers::enabled())
		{
			Region3D extent{};
			getMaximumPathfindExtent(&extent);
			const Int width = static_cast<Int>(extent.hi.x) / RetailTerrainFire::CELL_SIZE + 1;
			const Int height = static_cast<Int>(extent.hi.y) / RetailTerrainFire::CELL_SIZE + 1;
			const Int border = terrainHeightMap->getBorderSizeInline();
			std::vector<UnsignedByte> types(width * height);
			for (Int x = 0; x < width; ++x)
				for (Int y = 0; y < height; ++y)
					types[x * height + y] = terrainHeightMap->getFlammability(x + border, y + border);
			retailFire().initialize(width, height, std::move(types));
		}

		Int i, j, minHt, maxHt;

		minHt = terrainHeightMap->getMaxHeightValue();
		maxHt = 0;

		for (j=0; j<m_mapDY; j++) {
			for (i=0; i<m_mapDX; i++) {
				Int cur = terrainHeightMap->getHeight(i,j);
				if (cur<minHt) minHt = cur;
				if (maxHt<cur) maxHt = cur;
			}
		}
		m_mapMinZ = terrainHeightMap->toWorldHeight(minHt);
		m_mapMaxZ = terrainHeightMap->toWorldHeight(maxHt);
	}
	else
		return FALSE;	//could not create heightmap object.  File not found?

	// Note - It is very important that this get called AFTER the map is read in.  jba.
	// enhancing functionality
	if( TerrainLogic::loadMap( filename, query ) == false )
	{
		REF_PTR_RELEASE(terrainHeightMap);
		return FALSE;
	}

	if (!query)
		assignHeightField(*terrainHeightMap);
	REF_PTR_RELEASE(terrainHeightMap);

	// Map file now contains lighting & time of day info.
	if( TheWritableGlobalData->setTimeOfDay( TheGlobalData->m_timeOfDay ) )
		TheGameClient->setTimeOfDay( TheGlobalData->m_timeOfDay );

	return TRUE;  // success

}

//-------------------------------------------------------------------------------------------------
/** Get the 3D extent of the terrain in world coordinates */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::getExtent( Region3D *extent ) const
{
	extent->lo.x = 0.0f;

	extent->lo.y = 0.0f;

	// Note - m_boundaries are stored in height map grids wide, so we have to
	// multiply by the grid width.
	if (!m_boundaries.empty()) {
		extent->hi.x = m_boundaries[m_activeBoundary].x*MAP_XY_FACTOR;
		extent->hi.y = m_boundaries[m_activeBoundary].y*MAP_XY_FACTOR;
	} else {
		extent->hi.x = 0.0f;
		extent->hi.y = 0.0f;
	}

	// Note - m_mapMin and Max Z are already in real coord space.
	extent->lo.z = m_mapMinZ;
	extent->hi.z = m_mapMaxZ;
}

//-------------------------------------------------------------------------------------------------
/** Get the 3D largest bounds defined in the map. */
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::getMaximumPathfindExtent( Region3D *extent ) const
{
	extent->lo.x = 0.0f;

	extent->lo.y = 0.0f;
	extent->hi.x = 0.0f;
	extent->hi.y = 0.0f;

	// Note - m_boundaries are stored in height map grids wide, so we have to
	// multiply by the grid width.
	size_t i;
	for (i=0; i<m_boundaries.size(); i++) {
		if (extent->hi.x < m_boundaries[i].x*MAP_XY_FACTOR) {
			extent->hi.x = m_boundaries[i].x*MAP_XY_FACTOR;
		}
		if (extent->hi.y < m_boundaries[i].y*MAP_XY_FACTOR) {
			extent->hi.y = m_boundaries[i].y*MAP_XY_FACTOR;
		}
	}

	// Note - m_mapMin and Max Z are already in real coord space.
	extent->lo.z = m_mapMinZ;
	extent->hi.z = m_mapMaxZ;
}


//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DTerrainLogic::getExtentIncludingBorder( Region3D *extent ) const
{
	extent->lo.x = 0.0f;
	extent->lo.y = 0.0f;

	Real border = m_heightField.getBorderSize() * MAP_XY_FACTOR;
	extent->lo.x -= border;
	extent->lo.y -= border;
	extent->hi.x = (m_mapDX * MAP_XY_FACTOR)-border;
	extent->hi.y = (m_mapDY * MAP_XY_FACTOR)-border;
}

//-------------------------------------------------------------------------------------------------
Bool W3DTerrainLogic::isClearLineOfSight(const Coord3D& pos, const Coord3D& posOther) const
{
	return m_heightField.isClearLineOfSight(pos, posOther);
}

//-------------------------------------------------------------------------------------------------
/** W3D specific get height function for logical terrain */
//-------------------------------------------------------------------------------------------------
Real W3DTerrainLogic::getGroundHeight( Real x, Real y, Coord3D* normal ) const
{
	return m_heightField.getHeightMapHeight(x, y, normal);
}

//-------------------------------------------------------------------------------------------------
/** Get the height considering the layer. */
//-------------------------------------------------------------------------------------------------
Real W3DTerrainLogic::getLayerHeight( Real x, Real y, PathfindLayerEnum layer, Coord3D* normal, Bool clip ) const
{
	const Real height = getGroundHeight(x, y, normal);

	if (layer != LAYER_GROUND)
	{
		Coord3D loc;
		loc.x = x;
		loc.y = y;
		loc.z = height;
		if (layer == LAYER_WALL)
		{
			if (TheAI && TheAI->pathfinder() && (!clip || TheAI->pathfinder()->isPointOnWall(&loc)))
			{
				if (normal)
					normal->set(0.0f, 0.0f, 1.0f);
				return TheAI->pathfinder()->getWallHeightAt(loc);
			}
			else
			{
				return height;
			}
		}
		Bridge* pBridge;
		if ((pBridge = findBridgeLayerAt(&loc, layer, clip)) != nullptr)
		{
			Real bridgeHeight = pBridge->getBridgeHeight(&loc, normal);
			if (bridgeHeight > height)
			{
				return bridgeHeight;	// Don't return bridge height if it's in the ground.
			}
		}
		else if (clip && (pBridge = findBridgeLayerAt(&loc, layer, FALSE)) != nullptr &&
			pBridge->getAuthoredRampIndex() >= 0 && TheAI && TheAI->pathfinder() &&
			TheAI->pathfinder()->isPointOnWall(&loc))
		{
			if (normal)
				normal->set(0.0f, 0.0f, 1.0f);
			return TheAI->pathfinder()->getWallHeightAt(loc);
		}
	}

	return height;
}

//-------------------------------------------------------------------------------------------------
/** W3D isCliffCell for terrain logic */
//-------------------------------------------------------------------------------------------------
Bool W3DTerrainLogic::isCliffCell( Real x, Real y) const
{
	return m_heightField.isCliffCell(x, y);

}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void W3DTerrainLogic::crc( Xfer *xfer )
{

	// extend base class
	TerrainLogic::crc( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Xfer
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void W3DTerrainLogic::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// extend base class
	TerrainLogic::xfer( xfer );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void W3DTerrainLogic::loadPostProcess()
{

	// extend base class
	TerrainLogic::loadPostProcess();
	if (!m_heightField.takeLoadedFromSave())
		copyHeightFieldFromVisual();

}

void W3DTerrainLogic::copyHeightFieldFromVisual()
{
	WorldHeightMap *map = TheTerrainVisual ? TheTerrainVisual->getLogicHeightMap() : nullptr;
	if (map == nullptr)
		return;
	if (m_heightField.isLoaded() && m_heightField.getXExtent() == map->getXExtent() &&
		m_heightField.getYExtent() == map->getYExtent())
	{
		m_heightField.setSamples(map->getDataPtr(), map->getDataSize());
		return;
	}
	assignHeightField(*map);
}

void W3DTerrainLogic::assignHeightField(const WorldHeightMap &map)
{
	const Int width = map.getXExtent();
	const Int height = map.getYExtent();
	std::vector<UnsignedByte> cliffs(static_cast<std::size_t>(width) * height);
	if (map.hasCliffStates())
		for (Int y = 0; y < height; ++y)
			for (Int x = 0; x < width; ++x)
				cliffs[static_cast<std::size_t>(y) * width + x] = map.getCliffState(x, y) ? 1 : 0;
	m_heightField.assign(width, height, map.getBorderSizeInline(), map.getHeightScale(), map.getHeightSampleBytes(),
		map.getDataPtr(), map.getDataSize(), std::move(cliffs));
}
