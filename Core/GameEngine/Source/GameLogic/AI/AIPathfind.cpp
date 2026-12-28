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

// AIPathfind.cpp
// AI pathfinding system
// Author: Michael S. Booth, October 2001
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "WWMath/wwmath.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/CellReach.h"
#include "GameLogic/PathfindReachRules.h"
#include "GameLogic/Pathfinder/PathfindCycleGuard.h"
#include "GameLogic/Pathfinder/PathfindConstants.h"

#include "Common/PerfTimer.h"
#include "Common/Player.h"
#include "Common/CRCDebug.h"
#include "Common/GlobalData.h"
#include "Common/GameState.h"
#include "Common/LatchRestore.h"
#include "Common/ThingTemplate.h"
#include "Common/ThingFactory.h"

#include "GameClient/Line2D.h"

#include "GameLogic/AI.h"
#include "GameLogic/FeatureFence.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/GoalReservationRules.h"
#include "GameLogic/GuardStepAside.h"
#include "GameLogic/HouseFringe.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "Common/RetailSaveBlocks.h"

#include <limits>
#include <map>
#include <queue>
#include <set>

static Bool isSameHorde(const Object* obj, const Object* unit);
#include "GameLogic/Module/CastleBehavior.h"
#include "Common/ModuleFactory.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RetailSiegeDocking.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailWallMesh.h"
#include "GameLogic/Module/RetailGate.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

#include "Common/UnitTimings.h" //Contains the DO_UNIT_TIMINGS define jba.

#define no_INTENSE_DEBUG

#define DEBUG_QPF

#ifdef INTENSE_DEBUG
#include "GameLogic/ScriptEngine.h"
#endif

#include "Common/Xfer.h"
#include "GameLogic/BlockRoute.h"
#include "GameLogic/CellRoute.h"
#include "GameLogic/RouteMapView.h"
#include "GameLogic/RouteStraightening.h"
#include "Common/XferCRC.h"

//------------------------------------------------------------------------------ Performance Timers
#include "Common/PerfMetrics.h"

//-------------------------------------------------------------------------------------------------


static inline Bool IS_IMPASSABLE(PathfindCell::CellType type) {
	// Return true if cell is impassable to ground units. jba. [8/18/2003]
	if (type==PathfindCell::CELL_IMPASSABLE) {
		return true;
	}
	if (type==PathfindCell::CELL_OBSTACLE) {
		return true;
	}
	if (type==PathfindCell::CELL_BRIDGE_IMPASSABLE) {
		return true;
	}
	return false;
}


struct TCheckMovementInfo
{
	// Input
	ICoord2D					cell;
	PathfindLayerEnum layer;
	Int								radius;
	Bool							centerInCell;
	Bool							considerTransient;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	const std::set<ObjectID>* departingGroup = nullptr;
	const ICoord2D* previousCell = nullptr;
	const Object* soleContact = nullptr;
	// Output
	Int								allyFixedCount;
	Bool							enemyFixed;
	Bool							allyMoving;
	Bool							allyGoal;
};

//-----------------------------------------------------------------------------------
static Int frameToShowObstacles;

//----------------------- Pathfinder ---------------------------------------

Pathfinder::Pathfinder() :m_map(nullptr)
{
	debugPath = nullptr;
	PathfindCellInfo::allocateCellInfos();
	reset();
}

Pathfinder::~Pathfinder()
{
	PathfindCellInfo::reportAndResetCostStats();
	PathfindCellInfo::releaseCellInfos();
}

void Pathfinder::reset()
{
	PathfindCellInfo::reportAndResetCostStats();
	RetailWallMesh::clearCache();
	m_retailTrackedFootprints.clear();
	m_humanImpassableCells.clear();
	frameToShowObstacles = 0;
	DEBUG_LOG(("Pathfind cell is %d bytes, PathfindCellInfo is %d bytes", sizeof(PathfindCell), sizeof(PathfindCellInfo)));

	delete [] m_blockOfMapCells;
	m_blockOfMapCells = nullptr;

	delete [] m_map;
	m_map = nullptr;

	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		m_layers[i].reset();
	}

	// reset the pathfind grid
	m_extent.lo.x=m_extent.lo.y=m_extent.hi.x=m_extent.hi.y=0;
	m_logicalExtent.lo.x=m_logicalExtent.lo.y=m_logicalExtent.hi.x=m_logicalExtent.hi.y=0;
	m_openList.reset();
	m_closedList.reset();

	m_ignoreObstacleID = INVALID_ID;
	m_isTunneling = false;

	m_moveAlliesDepth = 0;

	// pathfind grid cells have not been classified yet
	m_isMapReady = false;
	m_hasLoadedReservations = FALSE;
	m_retailRouteRevision = 1;
	m_cumulativeCellsAllocated = 0;

	debugPathPos.x = 0.0f;
	debugPathPos.y = 0.0f;
	debugPathPos.z = 0.0f;

	deleteInstance(debugPath);
	debugPath = nullptr;

	m_frameToShowObstacles = 0;

	for (m_queuePRHead=0; m_queuePRHead<PATHFIND_QUEUE_LEN; m_queuePRHead++) {
		m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;
	}
	m_queuePRHead = 0;
	m_queuePRTail = 0;

	m_numWallPieces = 0;
	m_retailWallPieces.clear();
	for (i=0; i<MAX_WALL_PIECES; ++i)
	{
		m_wallPieces[i] = INVALID_ID;
	}

	if (TheAI && TheAI->getAiData()) {
		m_wallHeight = TheAI->getAiData()->m_wallHeight;
	}
	else
	{
		m_wallHeight = 0.0f;
	}
	m_zoneManager.reset();
}

/**
 * Adds a piece of a wall.
 */
static Bool isInactiveAuthoredWall(const Object* object)
{
	if (!object || !object->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) || !object->isEffectivelyDead())
		return FALSE;
	const auto* geometry = RetailWallMesh::forObject(*object);
	if (!geometry || (geometry->wall.empty() && !geometry->hasRamp[0] && !geometry->hasRamp[1]))
		return FALSE;
	static const NameKeyType inactiveBody = NAMEKEY("InactiveBody");
	for (BehaviorModule** module = object->getBehaviorModules(); module && *module; ++module)
		if ((*module)->getModuleNameKey() == inactiveBody && (*module)->getBody() == object->getBodyModule())
			return TRUE;
	return FALSE;
}

static Bool isRetailWalkableWall(const Object* object)
{
	return object->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) && !object->isDestroyed() &&
		(!object->isEffectivelyDead() || isInactiveAuthoredWall(object)) &&
		!object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) &&
		!object->testStatus(OBJECT_STATUS_CAN_NOT_WALK_ON);
}

void Pathfinder::refreshRetailWallLayer()
{
	m_wallRemovalPending = FALSE;
	if (m_isMapReady && !(TheGameState && TheGameState->isInLoadGame()))
	{
		m_layers[LAYER_WALL].rebuildWallCells(m_extent, m_retailWallPieces);
		for (Bridge* bridge = TheTerrainLogic->getFirstBridge(); bridge; bridge = bridge->getNext())
		{
			const Int layer = bridge->getLayer();
			if (bridge->getAuthoredRampIndex() >= 0 && layer > LAYER_GROUND && layer < LAYER_WALL)
			{
				m_layers[layer].classifyCells();
				m_zoneManager.setZoneUpdateFrame(TheGameLogic->getFrame());
			}
		}
	}
}

Pathfinder::WallRemovalBatch::WallRemovalBatch(Pathfinder& pathfinder)
	: m_pathfinder(pathfinder)
{
	++m_pathfinder.m_wallRemovalBatchDepth;
}

Pathfinder::WallRemovalBatch::~WallRemovalBatch()
{
	if (--m_pathfinder.m_wallRemovalBatchDepth == 0 && m_pathfinder.m_wallRemovalPending)
		m_pathfinder.refreshRetailWallLayer();
}

void Pathfinder::addWallPiece(Object *wallPiece)
{
	{
		if (!isRetailWalkableWall(wallPiece))
			return;
		const ObjectID id = wallPiece->getID();
		const auto pos = std::lower_bound(m_retailWallPieces.begin(), m_retailWallPieces.end(), id);
		if (pos == m_retailWallPieces.end() || *pos != id)
			m_retailWallPieces.insert(pos, id);
		refreshRetailWallLayer();
		if (RetailWallMesh::forObject(*wallPiece))
			TheTerrainLogic->syncAuthoredRamps(wallPiece);
		return;
	}
	if (m_numWallPieces<MAX_WALL_PIECES-1) {
		m_wallPieces[m_numWallPieces] = wallPiece->getID();
		m_numWallPieces++;
	}
}

/**
 * Removes a piece of a wall
 */
void Pathfinder::removeWallPiece(Object *wallPiece)
{

	// sanity
  if( wallPiece == nullptr )
		return;

	{
		const ObjectID id = wallPiece->getID();
		const auto pos = std::lower_bound(m_retailWallPieces.begin(), m_retailWallPieces.end(), id);
		if (pos != m_retailWallPieces.end() && *pos == id)
		{
			TheTerrainLogic->removeAuthoredRamps(id);
			m_retailWallPieces.erase(pos);
			if (m_wallRemovalBatchDepth > 0)
				m_wallRemovalPending = TRUE;
			else
				refreshRetailWallLayer();
		}
		return;
	}

	// find entry
	for( Int i = 0; i < m_numWallPieces; ++i )
	{

		// match by id
		if( m_wallPieces[ i ] == wallPiece->getID() )
		{

			// put the last id in the wall piece array here
			m_wallPieces[ i ] = m_wallPieces[ m_numWallPieces - 1 ];

			// we now have one less entry
			m_numWallPieces--;

			// all done
			return;

		}

	}

}

void Pathfinder::dropUnsupportedWallOccupants(const Object& wall)
{
	if (!m_isMapReady || (TheGameState && TheGameState->isInLoadGame()))
		return;

	const ObjectID wallID = wall.getID();
	for (Object* unit = TheGameLogic->getFirstObject(); unit; unit = unit->getNextObject())
	{
		if (unit->isDestroyed() || unit->isEffectivelyDead() || unit->getLayer() != LAYER_WALL ||
			!m_layers[LAYER_WALL].isPointOnWall(&wallID, 1, unit->getPosition()) ||
			isPointOnWall(unit->getPosition()))
			continue;

		removeGoal(unit);
		if (AIUpdateInterface* ai = unit->getAIUpdateInterface())
		{
			ai->setLocomotorGoalNone();
			ai->destroyPath();
		}
		unit->setDestinationLayer(LAYER_GROUND);
		unit->setLayer(LAYER_GROUND);
		Coord3D ground = *unit->getPosition();
		ground.z = TheTerrainLogic->getGroundHeight(ground.x, ground.y);
		unit->setPosition(&ground);
	}
}

Real Pathfinder::getWallHeightAt(const Coord3D& position)
{
	Bool found = FALSE;
	Real height = m_wallHeight;
	{
		ICoord2D cellIndex;
		if (!m_layers[LAYER_WALL].isUnused() && !worldToCell(&position, &cellIndex))
		{
			const PathfindCell* cell = m_layers[LAYER_WALL].getCell(cellIndex.x, cellIndex.y);
			if (cell && cell->getWallHeightBand())
				return m_layers[LAYER_WALL].getAuthoredWallHeight(cell->getWallHeightBand());
		}
		for (ObjectID id : m_retailWallPieces)
		{
			const Object* wall = TheGameLogic->findObjectByID(id);
			const auto* authored = wall ? RetailWallMesh::forObject(*wall) : nullptr;
			Bool authoredCell = authored && RetailWallMesh::contains(*authored, position);
			if (authored && !authored->wall.empty())
			{
				Coord3D corner = position;
				corner.x = REAL_TO_INT_FLOOR(position.x / PATHFIND_CELL_SIZE_F) * PATHFIND_CELL_SIZE_F;
				corner.y = REAL_TO_INT_FLOOR(position.y / PATHFIND_CELL_SIZE_F) * PATHFIND_CELL_SIZE_F;
				for (Int x = 0; x < 2 && !authoredCell; ++x)
					for (Int y = 0; y < 2 && !authoredCell; ++y)
					{
						Coord3D sample = corner;
						sample.x += x * PATHFIND_CELL_SIZE_F;
						sample.y += y * PATHFIND_CELL_SIZE_F;
						authoredCell = RetailWallMesh::contains(*authored, sample);
					}
			}
			if (authoredCell)
			{
				if (!found || authored->wallHeight > height)
					height = authored->wallHeight;
				found = TRUE;
				continue;
			}
			if (!SiegeDockingBehavior::find(wall) || !m_layers[LAYER_WALL].isPointOnWall(&id, 1, &position))
				continue;
			const Real top = wall->getPosition()->z + wall->getGeometryInfo().getMaxHeightAbovePosition();
			if (!found || top > height)
				height = top;
			found = TRUE;
		}
	}
	return height;
}

Bool Pathfinder::getScalableWallHeightAt(const Coord3D& position, Real& height)
{
	const PathfindCell* cell = getCell(LAYER_GROUND, &position);
	return cell && cell->getScalableObstacleHeightAt(position, height);
}

Bool Pathfinder::isPointOnWall(const Coord3D *pos)
{
	if (m_retailWallPieces.empty()) return false;
	for (ObjectID id : m_retailWallPieces)
	{
		const Object* wall = TheGameLogic->findObjectByID(id);
		const auto* authored = wall ? RetailWallMesh::forObject(*wall) : nullptr;
		if (authored && !authored->wall.empty() && RetailWallMesh::contains(*authored, *pos))
			return true;
	}
	if (m_layers[LAYER_WALL].isUnused()) return false;
	PathfindLayerEnum layer = (PathfindLayerEnum)LAYER_WALL;
	PathfindCell *cell = getCell(layer, pos);
	// make sure the layer matches, since getCell can return ground layer cells if the pos is 'off' the bridge/wall
	if (cell && cell->getLayer() == layer) {
		if (cell->getType() == PathfindCell::CELL_CLEAR) {
			return true;
		}
	}
	return false;
}

/**
 * Adds a bridge & returns the layer.
 */
PathfindLayerEnum Pathfinder::addBridge(Bridge *theBridge)
{
	Int layer = LAYER_GROUND+1;
	while (layer<=LAYER_WALL) {
		if (m_layers[layer].isUnused()) {
			if (m_layers[layer].init(theBridge, (PathfindLayerEnum)layer) ) {
				return (PathfindLayerEnum)layer;
			}
			DEBUG_LOG(("WARNING: Bridge failed to init in pathfinder"));
			return LAYER_GROUND; // failed to init, usually cause off of the map.  jba.
		}
		layer++;
	}
	DEBUG_CRASH(("Ran out of bridge layers."));
	return LAYER_GROUND;
}

PathfindLayerEnum Pathfinder::addAuthoredRamp(Bridge* bridge, PathfindLayerEnum preferred)
{
	Int i = preferred > LAYER_GROUND && preferred < LAYER_WALL && m_layers[preferred].isUnused() ? preferred : LAYER_GROUND + 1;
	while (i < LAYER_WALL && !m_layers[i].isUnused())
		++i;
	if (i >= LAYER_WALL)
		return LAYER_INVALID;
	const auto layer = static_cast<PathfindLayerEnum>(i);
	if (!m_layers[i].init(bridge, layer))
		return LAYER_INVALID;
	bridge->setLayer(layer);
	if (m_map)
	{
		m_layers[i].allocateCells(&m_extent);
		m_layers[i].classifyCells();
		if (m_isMapReady && !(TheGameState && TheGameState->isInLoadGame()))
		{
			rebuildRampGround(rampGroundCells(bridge));
			m_zoneManager.setZoneUpdateFrame(TheGameLogic->getFrame());
		}
	}
	return layer;
}

void Pathfinder::removeAuthoredRamp(Bridge* bridge)
{
	const Int layer = bridge->getLayer();
	if (layer <= LAYER_GROUND || layer >= LAYER_WALL)
		return;
	const IRegion2D cells = rampGroundCells(bridge);
	if (m_map)
	{
		for (Int x = cells.lo.x; x <= cells.hi.x; ++x)
			for (Int y = cells.lo.y; y <= cells.hi.y; ++y)
			{
				PathfindCell* cell = m_layers[layer].getCell(x, y);
				if (!cell || cell->getConnectLayer() == LAYER_INVALID)
					continue;
				const Int target = cell->getConnectLayer();
				PathfindCell* other = target == LAYER_GROUND ? &m_map[x][y] : m_layers[target].getCell(x, y);
				if (other && other->getConnectLayer() == layer)
					other->setConnectLayer(LAYER_INVALID);
			}
	}
	m_layers[layer].reset();
	if (m_map)
		rebuildRampGround(cells);
	if (m_isMapReady && !(TheGameState && TheGameState->isInLoadGame()))
		m_zoneManager.setZoneUpdateFrame(TheGameLogic->getFrame());
}

IRegion2D Pathfinder::rampGroundCells(const Bridge* bridge) const
{
	const Region2D* bounds = bridge->getBounds();
	IRegion2D cells;
	cells.lo.x = MAX(m_extent.lo.x, REAL_TO_INT_FLOOR(bounds->lo.x / PATHFIND_CELL_SIZE_F) - 1);
	cells.hi.x = MIN(m_extent.hi.x, REAL_TO_INT_CEIL(bounds->hi.x / PATHFIND_CELL_SIZE_F) + 1);
	cells.lo.y = MAX(m_extent.lo.y, REAL_TO_INT_FLOOR(bounds->lo.y / PATHFIND_CELL_SIZE_F) - 1);
	cells.hi.y = MIN(m_extent.hi.y, REAL_TO_INT_CEIL(bounds->hi.y / PATHFIND_CELL_SIZE_F) + 1);
	return cells;
}

Bool Pathfinder::footprintTouches(const Object* obj, const IRegion2D& cells) const
{
	std::vector<Region2D> areas;
	std::vector<GeometryUpgrade::CollisionPart> parts;
	if (GeometryUpgrade::collectCollisionParts(*obj, parts, TRUE))
		for (const auto& part : parts)
		{
			Region2D bounds;
			part.shape->get2DBounds(part.position, obj->getOrientation(), bounds);
			areas.push_back(bounds);
		}
	Region2D bounds;
	obj->getGeometryInfo().get2DBounds(*obj->getPosition(), obj->getOrientation(), bounds);
	areas.push_back(bounds);
	const auto* authored = RetailWallMesh::forObject(*obj);
	if (authored && !authored->wall.empty())
	{
		Region2D wall = {authored->wall.front().asCoord2D(), authored->wall.front().asCoord2D()};
		for (const auto& point : authored->wall)
			wall.uniteWith(point.asCoord2D());
		areas.push_back(wall);
	}
	for (const Region2D& area : areas)
		if (REAL_TO_INT_FLOOR(area.hi.x / PATHFIND_CELL_SIZE_F) + 1 >= cells.lo.x &&
			REAL_TO_INT_FLOOR(area.lo.x / PATHFIND_CELL_SIZE_F) - 1 <= cells.hi.x &&
			REAL_TO_INT_FLOOR(area.hi.y / PATHFIND_CELL_SIZE_F) + 1 >= cells.lo.y &&
			REAL_TO_INT_FLOOR(area.lo.y / PATHFIND_CELL_SIZE_F) - 1 <= cells.hi.y)
			return TRUE;
	return FALSE;
}

void Pathfinder::rebuildRampGround(const IRegion2D& cells)
{
	const Bool live = m_isMapReady && !(TheGameState && TheGameState->isInLoadGame());
	std::vector<Object*> footprints;
	if (live)
		for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			if (m_retailTrackedFootprints.contains(obj->getID()) && footprintTouches(obj, cells))
				footprints.push_back(obj);
	for (Object* obj : footprints)
		classifyObjectFootprint(obj, FALSE, FALSE);
	for (Int x = cells.lo.x; x <= cells.hi.x; ++x)
		for (Int y = cells.lo.y; y <= cells.hi.y; ++y)
		{
			PathfindCell& cell = m_map[x][y];
			if (cell.getType() == PathfindCell::CELL_BRIDGE_IMPASSABLE || cell.getType() == PathfindCell::CELL_CLEAR)
				cell.setType(unlayeredGroundType(x, y));
		}
	for (Int other = LAYER_GROUND + 1; other <= LAYER_LAST; ++other)
		if (!m_layers[other].isUnused())
			m_layers[other].markGroundClearance(cells);
	for (Object* obj : footprints)
		classifyObjectFootprint(obj, TRUE, FALSE);
}

/**
 * Updates an object's layer, making sure the object is actually on the bridge first.
 */
void Pathfinder::updateLayer(Object *obj, PathfindLayerEnum layer)
{
	if (layer != LAYER_GROUND) {
		if (!TheTerrainLogic->objectInteractsWithBridgeLayer(obj, layer)) {
			layer = TheTerrainLogic->objectInteractsWithBridgeLayer(obj, LAYER_WALL) ? LAYER_WALL : LAYER_GROUND;
		}
	}
	//DEBUG_LOG(("Object layer is %d", layer));
	obj->setLayer(layer);
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void Pathfinder::classifyFence( Object *obj, Bool insert )
{
	const Coord3D *pos = obj->getPosition();
  Real angle = obj->getOrientation();

 	Real halfsizeX = obj->getTemplate()->getFenceWidth()/2;
 	Real halfsizeY = PATHFIND_CELL_SIZE_F/10.0f;
 	Real fenceOffset = obj->getTemplate()->getFenceXOffset();

 	Real c = (Real)Cos(angle);
 	Real s = (Real)Sin(angle);

 	const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
 	Real ydx = s * STEP_SIZE;
 	Real ydy = -c * STEP_SIZE;
 	Real xdx = c * STEP_SIZE;
 	Real xdy = s * STEP_SIZE;

 	Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
 	Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

 	Real tl_x = pos->x - fenceOffset*c - halfsizeY*s;
 	Real tl_y = pos->y + halfsizeY*c - fenceOffset*s;

	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	// TheSuperHackers @fix Mauller 16/06/2025 Fixes uninitialized variables.
	cellBounds.hi.x = REAL_TO_INT_CEIL((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi.y = REAL_TO_INT_CEIL((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	Bool didAnything = false;

 	for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
 	{
 		Real x = tl_x;
 		Real y = tl_y;
 		for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
 		{
 			Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
 			Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);
 			if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
 			{
 				if (insert) {
 					ICoord2D pos;
 					pos.x = cx;
 					pos.y = cy;
					if (m_map[cx][cy].setTypeAsObstacle( obj, true, pos )) {
						didAnything = true;
 						m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
					}
 				}
				else {
					if (m_map[cx][cy].removeObstacle(obj)) {
						didAnything = true;
 						m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
					}
				}
				if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 				if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 				if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 				if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
 			}
 		}
 	}
	if (didAnything) {
		m_zoneManager.markZonesDirty();
		m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);
	}
}

Object* Pathfinder::detachRetailFootprintForTransform(Thing* thing)
{
	if (!TheAI || (TheGameState && TheGameState->isInLoadGame()))
		return nullptr;
	Object* obj = AsObject(thing);
	Pathfinder* pathfinder = TheAI->pathfinder();
	if (!obj || !pathfinder)
		return nullptr;
	const ObjectID id = obj->getID();
	if (!pathfinder->m_retailTrackedFootprints.contains(id) &&
		!std::binary_search(pathfinder->m_retailWallPieces.begin(), pathfinder->m_retailWallPieces.end(), id))
		return nullptr;
	if (obj->isKindOf(KINDOF_BLAST_CRATER))
		return nullptr;
	pathfinder->classifyObjectFootprint(obj, FALSE);
	return obj;
}

void Pathfinder::reattachRetailFootprintAfterTransform(Object* obj)
{
	const Coord3D& position = *obj->getPosition();
	if (std::isfinite(position.x) && std::isfinite(position.y) && std::isfinite(position.z) &&
		std::isfinite(obj->getOrientation()))
		TheAI->pathfinder()->classifyObjectFootprint(obj, TRUE);
}

void Pathfinder::refreshWallAfterHeightChange(Thing* thing)
{
	Object* object = AsObject(thing);
	if (!object || !object->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) ||
		!TheAI || (TheGameState && TheGameState->isInLoadGame()) ||
		!std::isfinite(object->getPosition()->z))
		return;
	Pathfinder* pathfinder = TheAI->pathfinder();
	const auto& pieces = pathfinder->m_retailWallPieces;
	if (std::binary_search(pieces.begin(), pieces.end(), object->getID()))
		pathfinder->addWallPiece(object);
}

void Pathfinder::classifyPinchedCells( const IRegion2D &cellBounds )
{
	Int i, j;

	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			m_map[i][j].setPinched(false);
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Int totalCount = 0;
				Int orthogonalCount = 0;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (j==l)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							totalCount++;
							if ((k==i) || (l==j)) {
								orthogonalCount++;
							}
						}

					}
				}
				if (orthogonalCount<2 || totalCount<4) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}

	for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
	{
		for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
		{
			if (m_map[i][j].getType() == PathfindCell::CELL_CLEAR) {
				Bool objectAdjacent = false;
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if ((k==i) && (l==j)) continue;
						if ((k!=i) && (l!=j)) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_OBSTACLE) {
							objectAdjacent = true;
							break;
						}

					}
				}
				if (objectAdjacent) {
					m_map[i][j].setPinched(true);
				}
			}
		}
	}
}

/**
 * Classify the cells under the given object
 * If 'insert' is true, object is being added
 * If 'insert' is false, object is being removed
 */
void Pathfinder::classifyObjectFootprint( Object *obj, Bool insert )
{
	classifyObjectFootprint(obj, insert, TRUE);
}

void Pathfinder::classifyObjectFootprint( Object *obj, Bool insert, Bool updateWalls )
{
	if (m_map == nullptr)
		return;
	if (!insert)
		m_retailTrackedFootprints.erase(obj->getID());
	else if (obj->leavesGroundOpen())
		return;
	if (insert && obj->getStatusBits().test(OBJECT_STATUS_MASKED))
	{
		const auto* castle = static_cast<const CastleBehavior*>(obj->findUpdateModule(NAMEKEY("CastleBehavior")));
		if (castle && castle->isUnpacked())
			return;
	}
	if (updateWalls && obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL))
	{
		if (insert)
			addWallPiece(obj);
		else if (obj->isDestroyed() || obj->isEffectivelyDead() || obj->testStatus(OBJECT_STATUS_CAN_NOT_WALK_ON))
			removeWallPiece(obj);
	}
	if (insert && obj->isEffectivelyDead() && !isInactiveAuthoredWall(obj) &&
		!obj->testStatus(OBJECT_STATUS_BOOKENDING) &&
		(obj->isKindOf(KINDOF_WALL_SEGMENT) || obj->isKindOf(KINDOF_WALL_GATE) ||
		 obj->isKindOf(KINDOF_WALL_HUB) || obj->isKindOf(KINDOF_DEFENSIVE_WALL) ||
		 obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL)))
		return;
	const auto* authored = obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) &&
		!obj->testStatus(OBJECT_STATUS_BOOKENDING) ? RetailWallMesh::forObject(*obj) : nullptr;
	if (authored && !authored->wall.empty())
	{
		Region2D bounds;
		bounds.lo = authored->wall.front().asCoord2D();
		bounds.hi = bounds.lo;
		for (const auto& point : authored->wall)
			bounds.uniteWith(point.asCoord2D());
		const Int left = MAX(m_extent.lo.x, REAL_TO_INT_FLOOR(bounds.lo.x / PATHFIND_CELL_SIZE_F));
		const Int right = MIN(m_extent.hi.x, REAL_TO_INT_FLOOR(bounds.hi.x / PATHFIND_CELL_SIZE_F));
		const Int bottom = MAX(m_extent.lo.y, REAL_TO_INT_FLOOR(bounds.lo.y / PATHFIND_CELL_SIZE_F));
		const Int top = MIN(m_extent.hi.y, REAL_TO_INT_FLOOR(bounds.hi.y / PATHFIND_CELL_SIZE_F));
		m_zoneManager.markZonesDirty();
		for (Int x = left; x <= right; ++x)
			for (Int y = bottom; y <= top; ++y)
			{
				Bool covered = FALSE;
				for (Int corner = 0; corner < 4 && !covered; ++corner)
				{
					Coord3D point = {Real(x + (corner & 1)) * PATHFIND_CELL_SIZE_F,
						Real(y + ((corner >> 1) & 1)) * PATHFIND_CELL_SIZE_F, 0.0f};
					covered = RetailWallMesh::contains(*authored, point);
				}
				if (!covered)
					continue;
				PathfindCell& cell = m_map[x][y];
				const Bool changed = insert ? cell.setTypeAsObstacle(obj, FALSE, {x, y}) : cell.removeObstacle(obj);
				if (changed)
					cell.setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
			}
		IRegion2D pinchBounds = {{left - 2, bottom - 2}, {right + 2, top + 2}};
		pinchBounds.intersectWith(m_extent);
		classifyPinchedCells(pinchBounds);
		if (insert)
			m_retailTrackedFootprints.insert(obj->getID());
	}
	if (obj->isKindOf(KINDOF_MINE)) {
		return;  // don't pathfind around mines.
	}

	if (obj->isKindOf(KINDOF_PROJECTILE)) {
		return;  // don't care about projectiles.
	}

	if (obj->isKindOf(KINDOF_BRIDGE_TOWER)) {
		return;  // It is important to not abuse bridge towers.
	}

	if (obj->getTemplate()->getFenceWidth() > 0.0f)
	{
		if (!obj->isKindOf(KINDOF_DEFENSIVE_WALL))
		{
			if (insert)
				m_retailTrackedFootprints.insert(obj->getID());
			classifyFence(obj, insert);
			return;
		}
	}

	if (!insert) {
		// Just in case, remove the object.  Remove checks that the object has been added before
		// removing, so it's safer to just remove it, as by the time some units "die", they've become
		// lifeless immobile husks of debris, but we still need to remove them.  jba.

    if ( obj->isKindOf( KINDOF_BLAST_CRATER ) ) // since these footprints are permanent, never remove them
      return;

		removeUnitFromPathfindMap(obj);
		if (updateWalls && obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL)) {
			const Bool checkFalling = !obj->isDestroyed() && obj->isEffectivelyDead() && !isInactiveAuthoredWall(obj) && !(TheGameState && TheGameState->isInLoadGame());
			if (checkFalling) {
				ObjectID curID = obj->getID();
				// Kill anybody on the wall.
				Object *obj;
				for (obj = TheGameLogic->getFirstObject(); obj; obj=obj->getNextObject()) {
					if (obj->getLayer() == LAYER_WALL) {
						if (m_layers[LAYER_WALL].isPointOnWall(&curID, 1, obj->getPosition()) &&
							(!isPointOnWall(obj->getPosition())))
						{
							// The object fell off the wall.
							// Destroy it.
							DamageInfo extraDamageInfo;
							extraDamageInfo.in.m_damageType = DAMAGE_FALLING;
							extraDamageInfo.in.m_deathType = DEATH_SPLATTED;
							extraDamageInfo.in.m_sourceID = obj->getID();
							extraDamageInfo.in.m_amount = HUGE_DAMAGE_AMOUNT;
							obj->attemptDamage(&extraDamageInfo);
						}
					}
				}
				// recalc the wall.
			}
		}
	}
	if (!obj->isKindOf(KINDOF_STRUCTURE)) {
		return;  // Only path around structures.
	}
	if (obj->isMobile()) {
		return; // mobile aren't obstacles.
	}
	if (obj->getGeometryInfo().getIsSmall())
	{
		const ThingTemplate* definition = obj->getTemplate();
		if (definition->getRotWKObjectData().additionalGeometries.empty() ||
			definition->getTemplateGeometryInfo().getIsSmall())
			return;
	}
	if (insert)
		m_retailTrackedFootprints.insert(obj->getID());

	if (obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F && ( ! obj->isKindOf( KINDOF_BLAST_CRATER ) ) )
  {
		return; // Don't add bounds that are up in the air.... unless a blast crater wants to do just that
	}
	internal_classifyObjectFootprint(obj, insert);
	if (!insert && obj->isEffectivelyDead())
		noteRetailRouteOpening();
}

static Bool shapeOverlapsPathfindCell(const GeometryInfo& shape, Real dx, Real dy, Real c, Real s)
{
	const Real halfCell = PATHFIND_CELL_SIZE_F * 0.5f;
	const Real major = shape.getMajorRadius();
	if (shape.getGeomType() != GEOMETRY_BOX)
	{
		const Real nearX = std::max(0.0f, std::abs(dx) - halfCell);
		const Real nearY = std::max(0.0f, std::abs(dy) - halfCell);
		return nearX * nearX + nearY * nearY < major * major;
	}

	const Real cellProjection = halfCell * (std::abs(c) + std::abs(s));
	return std::abs(dx * c + dy * s) < major + cellProjection &&
		std::abs(dy * c - dx * s) < shape.getMinorRadius() + cellProjection;
}

void Pathfinder::internal_classifyObjectFootprint( Object *obj, Bool insert )
{
	if (m_map == nullptr)
		return;
	const Coord3D *pos = obj->getPosition();

	IRegion2D cellBounds;
	cellBounds.lo.x = REAL_TO_INT_FLOOR((pos->x + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.lo.y = REAL_TO_INT_FLOOR((pos->y + 0.5f)/PATHFIND_CELL_SIZE_F);
	cellBounds.hi = cellBounds.lo;

	std::vector<GeometryUpgrade::CollisionPart> parts;
	if (GeometryUpgrade::collectCollisionParts(*obj, parts, TRUE))
	{
		m_zoneManager.markZonesDirty();
		const Real angle = obj->getOrientation();
		const Real c = WWMath::CosTrig(angle);
		const Real s = WWMath::SinTrig(angle);
		for (const auto& part : parts)
		{
			if (part.position.z - part.shape->getMaxHeightBelowPosition() - pos->z +
				obj->getHeightAboveTerrain() > PATHFIND_CELL_SIZE_F)
				continue;

			Region2D bounds;
			part.shape->get2DBounds(part.position, angle, bounds);
			IRegion2D cells;
			cells.lo.x = REAL_TO_INT_FLOOR(bounds.lo.x / PATHFIND_CELL_SIZE_F);
			cells.lo.y = REAL_TO_INT_FLOOR(bounds.lo.y / PATHFIND_CELL_SIZE_F);
			cells.hi.x = REAL_TO_INT_CEIL(bounds.hi.x / PATHFIND_CELL_SIZE_F) - 1;
			cells.hi.y = REAL_TO_INT_CEIL(bounds.hi.y / PATHFIND_CELL_SIZE_F) - 1;
			cells.intersectWith(m_extent);
			for (Int y = cells.lo.y; y <= cells.hi.y; ++y)
			{
				for (Int x = cells.lo.x; x <= cells.hi.x; ++x)
				{
					const Real dx = (x + 0.5f) * PATHFIND_CELL_SIZE_F - part.position.x;
					const Real dy = (y + 0.5f) * PATHFIND_CELL_SIZE_F - part.position.y;
					if (!shapeOverlapsPathfindCell(*part.shape, dx, dy, c, s))
						continue;

					PathfindCell& cell = m_map[x][y];
					const Bool changed = insert ? cell.setTypeAsObstacle(obj, FALSE, {x, y}) : cell.removeObstacle(obj);
					if (changed)
						cell.setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
					cellBounds.lo.x = std::min(cellBounds.lo.x, x);
					cellBounds.lo.y = std::min(cellBounds.lo.y, y);
					cellBounds.hi.x = std::max(cellBounds.hi.x, x);
					cellBounds.hi.y = std::max(cellBounds.hi.y, y);
				}
			}
		}
	}
	else switch(obj->getGeometryInfo().getGeomType())
	{
		case GEOMETRY_BOX:
		{
			m_zoneManager.markZonesDirty();
			Real angle = obj->getOrientation();

			Real halfsizeX = obj->getGeometryInfo().getMajorRadius();
			Real halfsizeY = obj->getGeometryInfo().getMinorRadius();

			Real c = (Real)Cos(angle);
			Real s = (Real)Sin(angle);

			const Real STEP_SIZE = PATHFIND_CELL_SIZE_F * 0.5f;	// in theory, should be PATHFIND_CELL_SIZE_F exactly, but needs to be smaller to avoid aliasing problems
			Real ydx = s * STEP_SIZE;
			Real ydy = -c * STEP_SIZE;
			Real xdx = c * STEP_SIZE;
			Real xdy = s * STEP_SIZE;

			Int numStepsX = REAL_TO_INT_CEIL(2.0f * halfsizeX / STEP_SIZE);
			Int numStepsY = REAL_TO_INT_CEIL(2.0f * halfsizeY / STEP_SIZE);

			Real tl_x = pos->x - halfsizeX*c - halfsizeY*s;
			Real tl_y = pos->y + halfsizeY*c - halfsizeX*s;

			for (Int iy = 0; iy < numStepsY; ++iy, tl_x += ydx, tl_y += ydy)
			{
				Real x = tl_x;
				Real y = tl_y;
				for (Int ix = 0; ix < numStepsX; ++ix, x += xdx, y += xdy)
				{
					Int cx = REAL_TO_INT_FLOOR((x + 0.5f)/PATHFIND_CELL_SIZE_F);
					Int cy = REAL_TO_INT_FLOOR((y + 0.5f)/PATHFIND_CELL_SIZE_F);

					if (cx >= 0 && cy >= 0 && cx < m_extent.hi.x && cy < m_extent.hi.y)
					{
						if (insert) {
							ICoord2D pos;
							pos.x = cx;
							pos.y = cy;
							if (m_map[cx][cy].setTypeAsObstacle( obj, false, pos )) {
 								m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
							}
						}
						else {
							if (m_map[cx][cy].removeObstacle(obj)) {
 								m_map[cx][cy].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
							}
						}
 						if (cellBounds.lo.x>cx) cellBounds.lo.x = cx;
 						if (cellBounds.lo.y>cy) cellBounds.lo.y = cy;
 						if (cellBounds.hi.x<cx) cellBounds.hi.x = cx;
 						if (cellBounds.hi.y<cy) cellBounds.hi.y = cy;
					}
				}
			}
		}
		break;

		case GEOMETRY_SPHERE:	// not quite right, but close enough
		case GEOMETRY_CYLINDER:
		{
			m_zoneManager.markZonesDirty();
			// fill in all cells that overlap as obstacle cells
			/// @todo This is a very inefficient circle-rasterizer
			ICoord2D topLeft, bottomRight;
			Coord2D center, delta;
			Real radius = obj->getGeometryInfo().getMajorRadius();
			Real r2, size;

			topLeft.x = REAL_TO_INT_FLOOR(0.5f + (pos->x - radius)/PATHFIND_CELL_SIZE_F)-1;
			topLeft.y = REAL_TO_INT_FLOOR(0.5f + (pos->y - radius)/PATHFIND_CELL_SIZE_F)-1;
			size = (radius/PATHFIND_CELL_SIZE_F);
			center.x = (pos->x/PATHFIND_CELL_SIZE_F);
			center.y = (pos->y/PATHFIND_CELL_SIZE_F);

			size += 0.4f;
			r2 = size*size;

			bottomRight.x = topLeft.x + 2*size + 2;
			bottomRight.y = topLeft.y + 2*size + 2;

			for( int j = topLeft.y; j < bottomRight.y; j++ )
			{
				for( int i = topLeft.x; i < bottomRight.x; i++ )
				{
					delta.x = i+0.5f - center.x;
					delta.y = j+0.5f - center.y;

					if (delta.x*delta.x + delta.y*delta.y <= r2)
					{
						if (i >= 0 && j >= 0 && i < m_extent.hi.x && j < m_extent.hi.y)
						{
							if (insert) {
								ICoord2D pos;
								pos.x = i;
								pos.y = j;
								if (m_map[i][j].setTypeAsObstacle( obj, false, pos )) {
 									m_map[i][j].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
								}
							}
							else {
								if (m_map[i][j].removeObstacle(obj)) {
 									m_map[i][j].setZone(PathfindZoneManager::UNINITIALIZED_ZONE);
								}
							}
 							if (cellBounds.lo.x>i) cellBounds.lo.x = i;
 							if (cellBounds.lo.y>j) cellBounds.lo.y = j;
 							if (cellBounds.hi.x<i) cellBounds.hi.x = i;
 							if (cellBounds.hi.y<j) cellBounds.hi.y = j;
						}
					}
				}
			}
		}
		break;
	}

	m_zoneManager.updateZonesForModify(m_map, m_layers, cellBounds, m_extent);

	cellBounds.lo.x -= 2;
	cellBounds.lo.y -= 2;
	cellBounds.hi.x += 2;
	cellBounds.hi.y += 2;

	Int i, j;

	cellBounds.intersectWith(m_extent);

	if (!insert) {
		for( j=cellBounds.lo.y; j<=cellBounds.hi.y; j++ )
		{
			for( i=cellBounds.lo.x; i<=cellBounds.hi.x; i++ )
			{
				if (m_map[i][j].getType()==PathfindCell::CELL_IMPASSABLE) {
					m_map[i][j].setType(PathfindCell::CELL_CLEAR);
				}
			}
		}
	}
	classifyPinchedCells(cellBounds);
}

/**
 * Classify the given map cell as WATER, CLIFF, etc.
 * Note that this does NOT classify cells as OBSTACLES.
 * OBSTACLE cells are classified only via objects.
 * @todo optimize this - lots of redundant computation
 */
void Pathfinder::classifyMapCell( Int i, Int j , PathfindCell *cell)
{
	const Bool hasObstacle = cell->getType() == PathfindCell::CELL_OBSTACLE;
	cell->setPinched(false);
	const PathfindCell::CellType type = terrainCellType(i, j);
	cell->setType(hasObstacle ? PathfindCell::CELL_OBSTACLE : type);
	cell->releaseInfo();
}

PathfindCell::CellType Pathfinder::terrainCellType(Int i, Int j)
{
	Coord3D topLeftCorner, bottomRightCorner;

	topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F;

	topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;
	bottomRightCorner.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F;

	PathfindCell::CellType type = PathfindCell::CELL_CLEAR;
	if (TheTerrainLogic->isCliffCell(topLeftCorner.x, topLeftCorner.y))
	{
		type = PathfindCell::CELL_CLIFF;
	}

	if (type == PathfindCell::CELL_CLEAR)
	{
		const Real wadeDepth = TheAI->getAiData()->m_wadeWaterDepth;
		const Real deepDepth = TheAI->getAiData()->m_deepWaterDepth;
		const auto classifyWaterCorner = [wadeDepth, deepDepth, &type](Real x, Real y)
		{
			Real waterHeight, terrainHeight;
			if (TheTerrainLogic->isUnderwater(x, y, &waterHeight, &terrainHeight))
			{
				const Real depth = waterHeight - terrainHeight;
				if (depth > wadeDepth)
					type = PathfindCell::CELL_WATER;
				if (depth > deepDepth)
					type = PathfindCell::CELL_DEEP_WATER;
			}
		};
		classifyWaterCorner(topLeftCorner.x, topLeftCorner.y);
		classifyWaterCorner(topLeftCorner.x, bottomRightCorner.y);
		classifyWaterCorner(bottomRightCorner.x, bottomRightCorner.y);
		classifyWaterCorner(bottomRightCorner.x, topLeftCorner.y);
	}
	return type;
}

PathfindCell::CellType Pathfinder::unlayeredGroundType(Int x, Int y) const
{
	const PathfindCell::CellType type = terrainCellType(x, y);
	if (type != PathfindCell::CELL_CLEAR)
		return type;
	for (Int k = MAX(x - 1, m_extent.lo.x); k <= MIN(x + 1, m_extent.hi.x); ++k)
		for (Int l = MAX(y - 1, m_extent.lo.y); l <= MIN(y + 1, m_extent.hi.y); ++l)
			if ((k != x || l != y) && terrainCellType(k, l) == PathfindCell::CELL_CLIFF)
				return PathfindCell::CELL_CLIFF;
	return type;
}

/**
 * Set up for a new map.
 */
void Pathfinder::newMap()
{
	m_wallHeight = TheAI->getAiData()->m_wallHeight; // may be updated by map.ini.
	Region3D terrainExtent;
	TheTerrainLogic->getMaximumPathfindExtent( &terrainExtent );
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(terrainExtent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(terrainExtent.hi.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(terrainExtent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.y = REAL_TO_INT_FLOOR(terrainExtent.hi.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x--;
	bounds.hi.y--;
	Bool dataAllocated = false;
	if (m_extent.hi.x==bounds.hi.x && m_extent.hi.y==bounds.hi.y) {
		if (m_blockOfMapCells != nullptr && m_map!=nullptr) {
			dataAllocated = true;
		}
	}
	// For map load from file, we have to call newMap twice to do sequencing issues.
	// so the second time through, dataAllocated==TRUE, so we skip the allocate.
	if (!dataAllocated) {
		m_extent = bounds;
		DEBUG_ASSERTCRASH(m_map == nullptr, ("Can't reallocate pathfind cells."));
 		m_zoneManager.allocateBlocks(m_extent);
		// Allocate cells.
		m_blockOfMapCells = MSGNEW("PathfindMapCells") PathfindCell[(bounds.hi.x+1)*(bounds.hi.y+1)];
		m_map = MSGNEW("PathfindMapCells") PathfindCellP[bounds.hi.x+1];
		Int i;
		for (i=0; i<=bounds.hi.x; i++) {
			m_map[i] = &m_blockOfMapCells[i*(bounds.hi.y+1)];
		}
		for (i=0; i<LAYER_LAST; i++) {
			if (!m_layers[i].isUnused()) {
				m_layers[i].allocateCells(&m_extent);
			}
		}
	}
	m_retailWallPieces.clear();
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		if (isRetailWalkableWall(obj))
			m_retailWallPieces.push_back(obj->getID());
	std::sort(m_retailWallPieces.begin(), m_retailWallPieces.end());
	m_layers[LAYER_WALL].rebuildWallCells(m_extent, m_retailWallPieces);
	classifyMap();
	// Add existing objects.
	Object *obj;
	for( obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject() )
	{
		classifyObjectFootprint(obj, true);
	}

	m_isMapReady = true;
}

/**
 * Classify all cells in grid as obstacles, etc.
 */
void Pathfinder::classifyMap()
{
	m_retailTrackedFootprints.clear();

	Int i, j;
	// for now, sample cell corners and classify cell accordingly
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			PathfindCell& cell = m_map[i][j];
			if (cell.getType() == PathfindCell::CELL_OBSTACLE)
				cell.clearObstruction();
			classifyMapCell(i, j, &cell);
		}
	}
#if 1
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() == PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);
						}

					}
				}
			}
		}
	}
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getPinched()) {
				if (m_map[i][j].getType()==PathfindCell::CELL_CLEAR) {
					m_map[i][j].setType(PathfindCell::CELL_CLIFF);
				}
			}
		}
	}
	for( j=m_extent.lo.y; j<=m_extent.hi.y; j++ )
	{
		for( i=m_extent.lo.x; i<=m_extent.hi.x; i++ )
		{
			if (m_map[i][j].getType() == PathfindCell::CELL_CLIFF) {
				Int k, l;
				for (k=i-1; k<i+2; k++) {
					if (k<m_extent.lo.x || k> m_extent.hi.x) continue;
					for (l=j-1; l<j+2; l++) {
						if (l<m_extent.lo.y || l> m_extent.hi.y) continue;
						if (m_map[k][l].getType() == PathfindCell::CELL_CLEAR) {
							m_map[k][l].setPinched(true);
						}

					}
				}
			}
		}
	}
#endif
	for (i=0; i<LAYER_LAST; i++) {
		if (!m_layers[i].isUnused()) {
			m_layers[i].classifyCells();
		}
	}
	m_zoneManager.calculateZones(m_map, m_layers, m_extent);
}


/**
 * Force pathfind map recomputation.
 */
void Pathfinder::forceMapRecalculation()
{
	classifyMap();
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		classifyObjectFootprint(obj, TRUE);
	m_zoneManager.calculateZones(m_map, m_layers, m_extent);
}

/**
 * Show all cells touched in the last search
 */
void Pathfinder::debugShowSearch(  Bool pathFound  )
{
	if (!TheGlobalData->m_debugAI) {
		return;
	}
#if defined(RTS_DEBUG)
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);

	// show all explored cells for debugging
	PathfindCell *s;
	RGBColor color;
	color.red = color.blue = color.green = 1;
	if (!pathFound) {
		addIcon(nullptr, 0, 0, color);	 // erase.
	}

	for( s = m_openList.getHead(); s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.green = 0;
		color.blue = 1;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer() ) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, 200, color);
	}

	for( s = m_closedList.getHead(); s; s=s->getNextOpen() )
	{
		// create objects to show path - they decay
		RGBColor color;
		color.red = color.blue = 1;
		color.green = 0;
		if (!pathFound)	color.blue = 0;

		Int length=200;
		if (!pathFound)
			length *= 2;

		Coord3D pos;
		pos.x = ((Real)s->getXIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)s->getYIndex() + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, s->getLayer()) + 0.5f;
		addIcon(&pos, PATHFIND_CELL_SIZE_F*.6f, length, color);
	}
#endif
}

Locomotor* Pathfinder::chooseBestLocomotorForPosition(PathfindLayerEnum layer, LocomotorSet* locomotorSet, const Coord3D* pos )
{
	Int x = REAL_TO_INT_FLOOR(pos->x/PATHFIND_CELL_SIZE);
	Int y = REAL_TO_INT_FLOOR(pos->y/PATHFIND_CELL_SIZE);
	PathfindCell* cell = getCell(layer, x, y );
	// off the map? call it CELL_CLEAR...
	PathfindCell::CellType celltype = cell ? cell->getType() : PathfindCell::CELL_CLEAR;

	LocomotorSurfaceTypeMask acceptableSurfaces = validLocomotorSurfacesForCellType(celltype);
	return locomotorSet->findLocomotor(acceptableSurfaces);
}

/*static*/ LocomotorSurfaceTypeMask Pathfinder::validLocomotorSurfacesForCellType(PathfindCell::CellType t)
{
	switch (t)
	{
		case PathfindCell::CELL_CLEAR:
			return LOCOMOTORSURFACE_GROUND | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_WATER:
			return LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_DEEP_WATER:
			return LOCOMOTORSURFACE_DEEP_WATER | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_CLIFF:
			return LOCOMOTORSURFACE_CLIFF | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_RUBBLE:
			return LOCOMOTORSURFACE_RUBBLE | LOCOMOTORSURFACE_AIR;

		case PathfindCell::CELL_OBSTACLE:
		case PathfindCell::CELL_BRIDGE_IMPASSABLE:
		case PathfindCell::CELL_IMPASSABLE:
			return LOCOMOTORSURFACE_AIR;

		default:
			return NO_SURFACES;
	}
}

//
// Return true if we can move onto this position
//
Bool Pathfinder::validMovementTerrainCell( const PathfindCell* cell, LocomotorSurfaceTypeMask acceptableSurfaces )
{
	if (!cell)
		return false;
	const auto type = cell->getType();
	if (type == PathfindCell::CELL_OBSTACLE || type == PathfindCell::CELL_IMPASSABLE)
		return true;
	if (cell->getLayer() == LAYER_INVALID)
		return true;
	return (validLocomotorSurfacesForCellType(type) & acceptableSurfaces) != 0;
}

Bool Pathfinder::validMovementTerrain( PathfindLayerEnum layer, const Locomotor* locomotor, const Coord3D *pos)
{
	const Int x = REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE);
	const Int y = REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE);
	return validMovementTerrainCell(getCell(layer, x, y), locomotor->getLegalSurfaces());
}

//
// Releases the cells on the open & closed lists.
//
void Pathfinder::cleanOpenAndClosedLists() {
	Int count = 0;
	if (!m_openList.empty()) {
		count += PathfindCell::releaseOpenList(m_openList);
		m_openList.reset();
	}

	if (!m_closedList.empty()) {
		count += PathfindCell::releaseClosedList(m_closedList);
		m_closedList.reset();
	}

	m_cumulativeCellsAllocated += count;
}


//
// Return true if we can move onto this position
//
static Bool isPassableGateCell(const PathfindCell* cell, const Object* unit)
{
	return cell && cell->isPassableGate(unit);
}

static Bool crossesWallHeightBand(const PathfindCell* from, const PathfindCell* to)
{
	return from && from->getWallHeightBand() && to->getWallHeightBand() &&
		from->getWallHeightBand() != to->getWallHeightBand();
}

static Bool canTraverseScalableObstacle(const PathfindCell* cell, LocomotorSurfaceTypeMask surfaces, const Object* unit)
{
	if (!(surfaces & LOCOMOTORSURFACE_OBSTACLE) || !unit || cell->getType() != PathfindCell::CELL_OBSTACLE)
		return false;
	const AIUpdateInterface* ai = unit->getAI();
	return ai && ai->getLocomotorSet().canScaleWalls(unit) && cell->isScalableObstacle();
}

static LocomotorSurfaceTypeMask routingSurfaces(const LocomotorSet& locomotors, const Object* unit)
{
	const LocomotorSurfaceTypeMask surfaces = locomotors.getValidSurfaces();
	if ((surfaces & LOCOMOTORSURFACE_OBSTACLE) && !locomotors.canScaleWalls(unit))
		return surfaces & ~LOCOMOTORSURFACE_OBSTACLE;
	return surfaces;
}

static Bool isBlockedForHuman(const PathfindCell& cell, const Object* unit)
{
	if (!cell.isHumanImpassable() || !unit)
		return FALSE;
	const Player* owner = unit->getControllingPlayer();
	return owner && owner->getPlayerType() == PLAYER_HUMAN;
}

Bool Pathfinder::validMovementPosition( Bool isCrusher, LocomotorSurfaceTypeMask acceptableSurfaces,
																			 PathfindCell *toCell, PathfindCell *fromCell, const Object *unit )
{
	if (!toCell || crossesWallHeightBand(fromCell, toCell) || isBlockedForHuman(*toCell, unit))
		return false;

	// check if the destination cell is classified as an obstacle,
	// and we happen to be ignoring it
	if (toCell->isSoleObstacle( m_ignoreObstacleID ) ||
		((acceptableSurfaces & LOCOMOTORSURFACE_GROUND) && isPassableGateCell(toCell, unit)))
		return true;

	if (isCrusher && toCell->isObstacleFence()) {
		return true;
	}

	if (canTraverseScalableObstacle(toCell, acceptableSurfaces, unit))
		return true;

	// check validity of destination cell
	LocomotorSurfaceTypeMask cellSurfaces = validLocomotorSurfacesForCellType(toCell->getType());
	if ((cellSurfaces & acceptableSurfaces) == 0)
		return false;

	return true;
}

struct Pathfinder::DestinationClaims
{
	Int lowX, highX, lowY, highY;
	Int left, bottom, width, height;
	std::vector<unsigned char> blocked;

	static Bool projects(Object* obj)
	{
		auto* ai = obj->getAI();
		if (!ai || obj->getContainedBy() || obj->isEffectivelyDead() || obj->isKindOf(KINDOF_AIRCRAFT))
			return FALSE;
		return ai->getLastCommandSource() == CMD_FROM_SCRIPT && ai->isPlainGroundMove() &&
			!ai->isFollowingRetailGroupRoute() && obj->getLayer() == LAYER_GROUND;
	}

	void mark(Int x, Int y)
	{
		if (x >= left && x < left + width && y >= bottom && y < bottom + height)
			blocked[(y - bottom) * width + x - left] = 1;
	}

	Bool overlaps(Int x, Int y) const
	{
		for (Int j = y + lowY; j <= y + highY; ++j)
			for (Int i = x + lowX; i <= x + highX; ++i)
				if (blocked[(j - bottom) * width + i - left])
					return TRUE;
		return FALSE;
	}

	static HordeAIUpdate* separateMover(Object* unit)
	{
		HordeAIUpdate* ai = HordeAIUpdate::getForSeparateMove(unit);
		return ai && ai->getSeparateMoveEnd() ? ai : nullptr;
	}

	static PathfindReachRules::Footprint singleUnitShape(const Object& unit, const PathfindReachRules::Footprint& movement)
	{
		const AIUpdateInterface* ai = unit.getAI();
		if (!unit.isKindOf(KINDOF_MONSTER) || unit.isKindOf(KINDOF_GIANT_BIRD) || !ai || !ai->isDoingGroundMovement())
			return movement;
		return PathfindReachRules::monsterClaimFootprint(unit.getGeometryInfo().getBoundingCircleRadius(),
			unit.getTemplate()->getRotWKObjectData().pathfindDiameter, PATHFIND_CELL_SIZE_F);
	}

	void collect(Pathfinder& finder, Object* mover, const ICoord2D& origin, Int radius, Bool center, Int limit, Bool separateMove)
	{
		const PathfindReachRules::Footprint movement{radius, center != FALSE};
		const auto walker = separateMove || HordeContain::get(mover) ? movement : singleUnitShape(*mover, movement);
		lowX = lowY = -walker.radius;
		highX = highY = walker.radius - (walker.centered ? 0 : 1);
		if (HordeContain::get(mover))
		{
			const auto& shape = mover->getGeometryInfo();
			if (separateMove)
			{
				const auto across = PathfindReachRules::playerClaimSpan(shape.getMajorRadius(), PATHFIND_CELL_SIZE_F);
				const auto along = PathfindReachRules::playerClaimSpan(shape.getMinorRadius(), PATHFIND_CELL_SIZE_F);
				lowX = across.low;
				highX = across.high;
				lowY = along.low;
				highY = along.high;
			}
			else
			{
				const PathfindReachRules::HordeBody body{mover->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND) != FALSE,
					shape.getBoundingCircleRadius(), mover->getTemplate()->getRotWKObjectData().pathfindDiameter};
				const auto across = PathfindReachRules::scriptClaimSpan(body, shape.getMajorRadius(), PATHFIND_CELL_SIZE_F);
				const auto along = PathfindReachRules::scriptClaimSpan(body, shape.getMinorRadius(), PATHFIND_CELL_SIZE_F);
				lowX = across.low;
				highX = across.high;
				lowY = along.low;
				highY = along.high;
			}
		}

		Int reach = 0;
		while (limit > 0)
			limit -= 8 * ++reach - 2;
		left = origin.x - reach + lowX;
		bottom = origin.y - reach + lowY;
		width = 2 * reach + highX - lowX + 1;
		height = 2 * reach + highY - lowY + 1;
		blocked.assign(width * height, 0);

		const ObjectID ignored = mover->getAI()->getIgnoredObstacleID();
		const Bool heavy = mover->isKindOf(KINDOF_HEAVY_MELEE_HITTER);
		const auto blocks = [&](const Object* unit) {
			return unit && unit != mover && unit->getID() != ignored && !unit->isEffectivelyDead() &&
				!isSameHorde(mover, unit) && PathfindReachRules::blocksClaim(heavy, unit->isKindOf(KINDOF_HEAVY_MELEE_HITTER));
		};

		struct Owner
		{
			Object* unit;
			PathfindReachRules::ClaimPoint destination;
			HordeAIUpdate* separateMover;
		};
		std::map<ObjectID, Owner> owners;
		for (Object* unit = TheGameLogic->getFirstObject(); unit; unit = unit->getNextObject())
		{
			if (unit == mover || unit->getID() == ignored || unit->getContainedBy() || unit->isEffectivelyDead() ||
				unit->getLayer() != LAYER_GROUND || unit->getDestinationLayer() != LAYER_GROUND || unit->isKindOf(KINDOF_AIRCRAFT))
				continue;
			auto* ai = unit->getAI();
			PathfindReachRules::ClaimPoint destination;
			HordeAIUpdate* moving = separateMove ? separateMover(unit) : nullptr;
			if (moving)
				destination = *moving->getSeparateMoveEnd();
			else if (!separateMove && projects(unit))
			{
				const auto* last = !ai->isWaitingForPath() && ai->getPath() ? ai->getPath()->getLastNode() : nullptr;
				const Coord3D& end = last ? *last->getPosition() : *ai->friend_getRequestedDestination();
				destination = {end.x, end.y};
			}
			else
			{
				if (!HordeContain::get(unit))
					continue;
				const auto* hordeAI = dynamic_cast<const HordeAIUpdate*>(ai);
				if (!hordeAI || !hordeAI->isRestingForClaim())
					continue;
				destination = {unit->getPosition()->x, unit->getPosition()->y};
			}
			if (mover->getRelationship(unit) == ALLIES)
				owners.emplace(unit->getID(), Owner{unit, destination, moving});
		}

		for (Int y = bottom; y < bottom + height; ++y)
			for (Int x = left; x < left + width; ++x)
			{
				auto* cell = finder.getCell(LAYER_GROUND, x, y);
				if (!cell || cell->getGoalUnit() == INVALID_ID)
					continue;
				Object* owner = TheGameLogic->findObjectByID(cell->getGoalUnit());
				if (!blocks(owner) || mover->getRelationship(owner) != ALLIES)
					continue;
				Object* anchor = HordeContain::getAnchor(owner);
				if (owners.find((anchor ? anchor : owner)->getID()) == owners.end())
					mark(x, y);
			}

		const auto reserve = [&](const Object* unit, PathfindReachRules::ClaimPoint point, bool singleUnit = false) {
			if (!blocks(unit))
				return;
			Int r;
			Bool centered;
			finder.getRadiusAndCenter(unit, r, centered);
			const PathfindReachRules::Footprint movement{r, centered != FALSE};
			const auto shape = singleUnit ? singleUnitShape(*unit, movement) : movement;
			PathfindReachRules::reserveClaim(point, shape, {restsInCellCenter(unit, centered) != FALSE}, PATHFIND_CELL_SIZE_F,
				[this](int x, int y) { mark(x, y); });
		};
		for (const auto& entry : owners)
		{
			const auto& [unit, point, moving] = entry.second;
			const HordeContain* horde = HordeContain::get(unit);
			if (!horde)
			{
				reserve(unit, point, true);
				continue;
			}
			if (blocks(unit))
				mark(REAL_TO_INT_FLOOR(point.x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(point.y / PATHFIND_CELL_SIZE_F));
			if (moving && !PathfindReachRules::seatsCanReach(point, horde->getLargestSeatDistance(), {left, bottom, width, height}, PATHFIND_CELL_SIZE_F))
				continue;
			const auto& slots = horde->getActiveFormation()->m_layout.slots();
			const Coord3D& anchor = *unit->getPosition();
			for (const Object* member : *horde->getContainedItemsList())
			{
				if (!member || member->getContainedBy() != unit)
					continue;
				const Int slot = horde->getMemberSlot(member->getID());
				if (slot < 0 || static_cast<std::size_t>(slot) >= slots.size())
					continue;
				if (moving)
				{
					const Coord3D end{point.x, point.y, anchor.z};
					const Coord3D seat = horde->getMemberPositionAt(member->getID(), FALSE, end, moving->getClaimBearing(point));
					reserve(member, {seat.x, seat.y});
					continue;
				}
				const Coord3D& position = *member->getPosition();
				reserve(member, PathfindReachRules::memberClaim(point, {anchor.x, anchor.y}, {position.x, position.y}));
			}
		}
	}
};

namespace
{
Bool getGiantBirdDestinationRadiusAndCenter(const Object* obj, Int& iRadius, Bool& center)
{
	if (!obj->getAI()->isPlainFlightMove())
		return FALSE;
	const auto shape = PathfindReachRules::flightDestinationFootprint(
		obj->getGeometryInfo().getBoundingCircleRadius(),
		obj->getTemplate()->getRotWKObjectData().pathfindDiameter,
		PATHFIND_CELL_SIZE_F);
	iRadius = shape.radius;
	center = shape.centered;
	return TRUE;
}
}

/**
 * Checks to see if obj can occupy the pathfind cell at x,y.
 * Returns false if there is another unit's goal already there.
 * Assumes your locomotor already said you can go there.
 */
Bool Pathfinder::checkDestination(const Object *obj, Int cellX, Int cellY, PathfindLayerEnum layer, Int iRadius, Bool centerInCell,
	Bool ignoreAllyGoals, const DestinationClaims* claims, Bool plainFlight)
{
	if (claims && claims->overlaps(cellX, cellY))
		return FALSE;
	// If obj==nullptr, means we are checking for any ground units present.  jba.
	Int numCellsAbove = iRadius;
	if (centerInCell) numCellsAbove++;
	Bool checkForAircraft = false;
	Int i, j;
	ObjectID ignoreId = INVALID_ID;
	ObjectID objID = INVALID_ID;
	if (obj && obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
		checkForAircraft = obj->getAI()->isAircraftThatAdjustsDestination() || plainFlight;
		objID = obj->getID();
	}
	for (i=cellX-iRadius; i<cellX+numCellsAbove; i++) {
		for (j=cellY-iRadius; j<cellY+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(layer, i, j);
			if (!cell) {
				return false; // off the map, so can't place here.
			}

			if (checkForAircraft) {
				if (!cell->isAircraftGoal()) {
					continue;
				}
				if (cell->getGoalAircraft() == objID) {
					continue;
				}
				return false;
			}

			if (isBlockedForHuman(*cell, obj))
				return FALSE;

			if (cell->getType()==PathfindCell::CELL_OBSTACLE) {
				if (cell->isSoleObstacle( ignoreId ))
					continue;
				if (!isPassableGateCell(cell, obj))
					return false;
			}

			if (IS_IMPASSABLE(cell->getType())) {
				return false;
			}

			if (cell->getFlags() == PathfindCell::NO_UNITS) {
				continue;  // Nobody is here, so it's ok.
			}

			ObjectID goalUnitID = cell->getGoalUnit();
			if (goalUnitID == objID) {
				continue; // we got it.
			}

			if (goalUnitID == ignoreId) {
				continue; // we are ignoring it.
			}

			if (goalUnitID == INVALID_ID) {
				continue;
			}

			if (!obj) {
				return false;
			}
			Object *unit = TheGameLogic->findObjectByID(goalUnitID);
			if (!unit || unit->isEffectivelyDead()) {
				continue;
			}
			if (isSameHorde(obj, unit)) {
				if (claims)
					continue;
				return false;
			}

			// order matters: we want to know if I consider it to be an ally, not vice versa
			if (obj->getRelationship(unit) == ALLIES) {
				if (ignoreAllyGoals || claims) {
					continue;
				}
				if (obj->isKindOf(KINDOF_HEAVY_MELEE_HITTER) && !unit->isKindOf(KINDOF_HEAVY_MELEE_HITTER) &&
					obj->getAI() && obj->getAI()->isPlainGroundMove()) {
					continue;
				}
				return false; 	// Don't usurp your allies goals.  jba.
			}
			if (cell->getFlags()==PathfindCell::UNIT_PRESENT_FIXED) {
				Bool canCrush = obj->canCrushOrSquish(unit, TEST_CRUSH_OR_SQUISH);
				if (!canCrush) {
					return false; // Don't move to an occupied cell.
				}
			}
		}
	}
	return true;
}

static Bool isSameHorde(const Object* obj, const Object* unit)
{
	if (!obj || !unit)
		return FALSE;
	const Object* horde = HordeContain::get(obj) ? obj : obj->getContainedBy();
	return horde && HordeContain::get(horde) && (unit == horde || unit->getContainedBy() == horde);
}

static Bool bothPathThroughEachOther(const Object* mover, const Object* occupant)
{
	return mover->isKindOf(KINDOF_PATH_THROUGH_EACH_OTHER) && occupant->isKindOf(KINDOF_PATH_THROUGH_EACH_OTHER);
}

static Bool ignoresOccupantKind(const Object* mover, const Object* occupant, Bool ally)
{
	return (ally && (occupant->isKindOf(KINDOF_HORDE) || bothPathThroughEachOther(mover, occupant))) ||
		(mover->isKindOf(KINDOF_PATH_THROUGH_INFANTRY) && occupant->isKindOf(KINDOF_INFANTRY));
}

static Bool passesOverOccupant(const Object* mover, const Object* occupant, Bool ally)
{
	return mover->isKindOf(KINDOF_SUBMARINE) ||
		(ally && mover->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND) && !occupant->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND));
}

static Bool isInFootprint(const ICoord2D& center, Int radius, Int above, Int x, Int y)
{
	return x >= center.x - radius && x < center.x + above && y >= center.y - radius && y < center.y + above;
}

/**
 * Checks to see if obj can move through the pathfind cell at x,y.
 * Returns false if there are other units already there.
 * Assumes your locomotor already said you can go there.
 */
static Bool mayRunOver(const Object* mover, Object* occupant)
{
	return mover->isKindOf(KINDOF_HORDE)
		? mover->isKindOf(KINDOF_CAVALRY) && !occupant->isKindOf(KINDOF_HORDE) && !occupant->isAirborneTarget() && mover->hasCrushLevelOver(occupant)
		: mover->canCrushOrSquish( occupant, TEST_CRUSH_OR_SQUISH );
}

Bool Pathfinder::checkForMovement(const Object *obj, TCheckMovementInfo &info)
{
	info.allyFixedCount = 0;
	info.allyMoving = false;
	info.allyGoal = false;
	info.enemyFixed = false;

	const Int		maxAlly = 5;
	ObjectID		allies[maxAlly];
	Int					numAlly = 0;

	if (!obj) {
		return true; // not object can move there.
	}

	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId =  obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}

	Int numCellsAbove = info.radius;
	if (info.centerInCell) numCellsAbove++;
	Int i, j;
//	Bool isInfantry = obj->isKindOf(KINDOF_INFANTRY);
	for (i=info.cell.x-info.radius; i<info.cell.x+numCellsAbove; i++) {
		for (j=info.cell.y-info.radius; j<info.cell.y+numCellsAbove; j++) {
			PathfindCell	*cell = getCell(info.layer,i, j);
			if (!cell) {
				return false; // off the map, so can't move here.
			}
			if (isBlockedForHuman(*cell, obj))
				return FALSE;

			if (info.previousCell && isInFootprint(*info.previousCell, info.radius, numCellsAbove, i, j))
				continue;

			PathfindCell::CellFlags flags = cell->getFlags();
			if (flags == PathfindCell::NO_UNITS) {
				continue;  // Nobody is here, so it's ok.
			}
			if (flags != PathfindCell::UNIT_PRESENT_MOVING) {
				info.allyGoal = true;
			}

			ObjectID posUnit = cell->getPosUnit();
			if (posUnit == obj->getID()) {
				continue; // we got it.
			}

			if (posUnit == ignoreId) {
				continue; // we are ignoring this one.
			}

			Bool check = false;
			Object *unit = nullptr;
			if (flags == PathfindCell::UNIT_PRESENT_MOVING || flags == PathfindCell::UNIT_GOAL_OTHER_MOVING) {
				unit = TheGameLogic->findObjectByID(posUnit);
				const Bool movingAlly = unit && obj->getRelationship(unit) == ALLIES;
				if (movingAlly && !ignoresOccupantKind(obj, unit, TRUE) && !passesOverOccupant(obj, unit, TRUE)) {
					info.allyMoving = true;
				}
				if (info.considerTransient) {
					check = true;
				}
			}
			if (flags == PathfindCell::UNIT_PRESENT_FIXED) {
				check = true;
				unit = TheGameLogic->findObjectByID(posUnit);
			}
			if (check && unit!=nullptr) {
				if (obj->getAIUpdateInterface() && obj->getAIUpdateInterface()->getIgnoredObstacleID()==unit->getID()) {
					// Don't check if it's the ignored obstacle.
					check = false;
				}
			}
			if (!check || !unit) {
				continue;
			}
			if (info.soleContact)
			{
				if (unit != info.soleContact)
					return FALSE;
				continue;
			}
			if (isSameHorde(obj, unit)) {
				continue;
			}
			if (info.departingGroup && obj->getRelationship(unit) == ALLIES)
			{
				const Object* anchor = HordeContain::getAnchor(unit);
				if (info.departingGroup->contains(unit->getID()) ||
					(anchor && info.departingGroup->contains(anchor->getID())))
					continue;
			}

			const Bool ally = obj->getRelationship(unit) == ALLIES;
			if (ignoresOccupantKind(obj, unit, ally)) {
				continue;
			}
			if (passesOverOccupant(obj, unit, ally)) {
				info.allyGoal = false;
				continue;
			}
			if (!ally && obj->isKindOf(KINDOF_INFANTRY) && unit->isKindOf(KINDOF_INFANTRY)) {
				continue;
			}
			if (ally) {
				if (!unit->getAIUpdateInterface()) {
					return false;
				}
				if (unit->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND) && !obj->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND)) {
					return false;
				}
				Bool found = false;
				Int k;
				for (k=0; k<numAlly; k++) {
					if (allies[k] == unit->getID()) {
						found = true;
					}
				}
				if (!found) {
					info.allyFixedCount++;
					if (numAlly < maxAlly) {
						allies[numAlly] = unit->getID();
						numAlly++;
					}
				}
			} else {
				if (!mayRunOver(obj, unit)) {
					info.enemyFixed = true;
				}
			}
		}
	}
	return true;
}

static UnsignedInt occupantCost(const TCheckMovementInfo& info, Int dx, Int dy, Bool attackSearch)
{
	UnsignedInt cost = 0;
	const Bool near = dx < 10 && dy < 10;
	if (info.allyMoving && near && info.allyFixedCount == 0)
		cost += COST_DIAGONAL;
	if (info.allyFixedCount > 0)
		cost += COST_DIAGONAL;
	if (attackSearch && info.allyGoal)
		cost += 3*COST_ORTHOGONAL;
	return cost;
}

Pathfinder::NeighbourCheck Pathfinder::checkNeighbourForTest(const Object* obj, const Coord3D& to, Bool withPreviousCell, Bool attackSearch)
{
	NeighbourCheck result;
	getRadiusAndCenter(obj, result.radius, result.center);
	const Bool rests = restsInCellCenter(obj, result.center);
	const auto cellOf = [this, rests](const Coord3D& position) {
		Coord3D adjusted = position;
		if (!rests) {
			adjusted.x += PATHFIND_CELL_SIZE_F/2;
			adjusted.y += PATHFIND_CELL_SIZE_F/2;
		}
		ICoord2D cell;
		worldToCell(&adjusted, &cell);
		return cell;
	};
	result.from = cellOf(*obj->getPosition());
	result.to = cellOf(to);

	TCheckMovementInfo info;
	info.cell = result.to;
	info.layer = obj->getLayer();
	info.centerInCell = result.center;
	info.radius = result.radius;
	info.considerTransient = false;
	info.acceptableSurfaces = LOCOMOTORSURFACE_GROUND;
	info.previousCell = withPreviousCell ? &result.from : nullptr;
	result.passable = checkForMovement(obj, info);
	result.allies = info.allyFixedCount;
	result.allyMoving = info.allyMoving;
	result.goal = info.allyGoal;
	result.enemy = info.enemyFixed;
	result.cost = occupantCost(info, std::abs(result.to.x - result.from.x), std::abs(result.to.y - result.from.y), attackSearch);
	return result;
}

/**
 * Adjusts a coordinate to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!restsInCellCenter(obj, center)) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  restsInCellCenter(obj, center), *pos, LAYER_GROUND);
}

/**
 * Adjusts a goal position to the center of it's cell.
 */
// Snaps the current position to it's grid location.
void Pathfinder::snapClosestGoalPosition(Object *obj, Coord3D *pos)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *pos;
	if (!restsInCellCenter(obj, center)) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(pos);
	worldToCell( &adjustDest, &cell );
	adjustCoordToCell(cell.x, cell.y,  restsInCellCenter(obj, center), *pos, LAYER_GROUND);
	if (checkDestination(obj, cell.x, cell.y , layer, iRadius, center)) {
		return;
	}

	// Try adjusting by 1.
	Int i,j;
	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			if (checkDestination(obj, i, j, layer, iRadius, center)) {
				adjustCoordToCell(i, j, restsInCellCenter(obj, center), *pos, layer);
				return;
			}
		}
	}

	if (iRadius > 0)
		return;

	// Try to find an unoccupied cell.
	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			PathfindCell* newCell = getCell(layer, i, j);
			if (!newCell)
				continue;

			if (newCell->getGoalUnit() == INVALID_ID || newCell->getGoalUnit() == obj->getID()) {
				adjustCoordToCell(i, j, restsInCellCenter(obj, center), *pos, layer);
				return;
			}
		}
	}

	for (i = cell.x - 1; i < cell.x + 2; i++) {
		for (j = cell.y - 1; j < cell.y + 2; j++) {
			PathfindCell* newCell = getCell(layer, i, j);
			if (!newCell)
				continue;

			if (newCell->getFlags()!=PathfindCell::UNIT_PRESENT_FIXED) {
				adjustCoordToCell(i, j, restsInCellCenter(obj, center), *pos, layer);
				return;
			}
		}
	}
}

/**
 * Returns coordinates of goal.
 *
 */
Bool Pathfinder::goalPosition(Object *obj, Coord3D *pos)
{
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return false; // only consider ai objects.
	const auto& shape = ai->getPathfindGoalShape();
	ICoord2D cell = *ai->getPathfindGoalCell();
	pos->zero();
	if (cell.x<0 || cell.y<0) return false;
	pos->x = shape.coordinate(cell.x, PATHFIND_CELL_SIZE_F);
	pos->y = shape.coordinate(cell.y, PATHFIND_CELL_SIZE_F);
	pos->z = TheTerrainLogic->getLayerHeight(pos->x, pos->y, LAYER_GROUND);
	return true;
}


Bool Pathfinder::checkForAdjust(Object *obj, const LocomotorSet& locomotorSet, Bool isHuman,
																Int cellX, Int cellY, PathfindLayerEnum layer,
																Int iRadius, Bool center, Coord3D *dest, const Coord3D *groupDest,
																const DestinationClaims* claims, Bool plainFlight)
{
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==nullptr) return false;
	if (cellP && cellP->getType() == PathfindCell::CELL_CLIFF) {
		return false;  // no final destinations on cliffs.
	}
	if (isHuman) {
		// check if new cell is in logical map.	(computer can move off logical map)
		if (cellX < m_logicalExtent.lo.x ||
				cellY < m_logicalExtent.lo.y ||
				cellX > m_logicalExtent.hi.x ||
				cellY > m_logicalExtent.hi.y) return false;
	}
	if (checkDestination(obj, cellX, cellY, layer, iRadius, center, FALSE, claims, plainFlight)) {
		adjustCoordToCell(cellX, cellY, plainFlight ? center : restsInCellCenter(obj, center), adjustDest, cellP->getLayer());
		Bool adjustedPathExists;
		if (obj->isKindOf(KINDOF_AIRCRAFT)) {
			adjustedPathExists = true;
		}	else {
			Bool pathExists = clientSafeQuickDoesPathExist(locomotorSet, obj->getPosition(), dest, obj);
			if (!pathExists && clientSafeQuickDoesPathExist(locomotorSet, dest, &adjustDest, obj)) {
				adjustedPathExists = true;
			} else {
				adjustedPathExists = clientSafeQuickDoesPathExist(locomotorSet, obj->getPosition(), &adjustDest, obj);
			}
		}
		if ( adjustedPathExists	) {
			if (groupDest) {
				tightenPath(obj, locomotorSet, &adjustDest, groupDest);
				// Check to see if it is a long way to get to the adjusted destination.
				Int cost = checkPathCost(obj, locomotorSet, groupDest, &adjustDest);
				Int dx = IABS(groupDest->x-adjustDest.x);
				Int dy = IABS(groupDest->y-adjustDest.y);
				if (1.4f*(dx+dy)<cost) {
					return false;
				}
			}
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

Bool Pathfinder::checkForLanding(Int cellX, Int cellY, PathfindLayerEnum layer,
																Int iRadius, Bool center, Coord3D *dest)
{
	Coord3D adjustDest;
	PathfindCell *cellP = getCell(layer, cellX, cellY);
	if (cellP==nullptr) return false;
	switch (cellP->getType())
	{
		case PathfindCell::CELL_CLIFF:
		case PathfindCell::CELL_WATER:
		case PathfindCell::CELL_DEEP_WATER:
		case PathfindCell::CELL_IMPASSABLE:
			return false;
	}
	if (checkDestination(nullptr, cellX, cellY, layer, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  center, adjustDest, cellP->getLayer());
		*dest = adjustDest;
		return true;
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to land at.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToLandingDestination(Object *obj, Coord3D *dest)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *dest;

	Region3D extent;
	TheTerrainLogic->getMaximumPathfindExtent(&extent);
	// If the object is off the map & the goal is off the map, it is a scripted setup, so just
	// go to the dest.
	if (!extent.containsWithin(dest->asCoord2D())) {
		if (!extent.containsWithin(obj->getPosition()->asCoord2D())) {
			return true;
		}
	}

	if (!center) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &adjustDest, &cell );

	Int limit = MAX_ADJUSTMENT_CELL_COUNT;
	Int i, j;
	i = cell.x;
	j = cell.y;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (checkForLanding(i,j, layer, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForLanding(i,j, layer, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}


/**
 * Find an unoccupied spot for a unit to move to.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustDestination(Object *obj, const LocomotorSet& locomotorSet, Coord3D *dest,
	const Coord3D *groupDest, DestinationSearch search)
{
	if( obj->isKindOf(KINDOF_PROJECTILE) )
	{
		return true; // missiles can go wherever they want to. jba.
	}

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Int iRadius;
	Bool center;
	const Bool plainFlight = search == DestinationSearch::PlainFlight &&
		getGiantBirdDestinationRadiusAndCenter(obj, iRadius, center);
	if (!plainFlight)
		getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D cellDest = *dest;
	if (!(plainFlight ? center : restsInCellCenter(obj, center))) {
		cellDest.x += PATHFIND_CELL_SIZE_F/2;
		cellDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	worldToCell( &cellDest, &cell );
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(dest);
	if (groupDest) {
		layer = TheTerrainLogic->getLayerForDestination(groupDest);
	}

	if (plainFlight)
		layer = LAYER_GROUND;
	Int i = cell.x;
	Int j = cell.y;
	// Check the center cell
	Coord3D adjustDest = *dest;
	DestinationClaims window;
	const DestinationClaims* claims = nullptr;
	const Bool separateMove = search == DestinationSearch::SeparatePlayerMove;
	if (!groupDest && layer == LAYER_GROUND &&
		(separateMove || (search == DestinationSearch::NearestInFirstRing && DestinationClaims::projects(obj))))
	{
		window.collect(*this, obj, cell, iRadius, center, TheGlobalData->m_maxCellsAdjustDestination, separateMove);
		claims = &window;
	}
	if (checkForAdjust(obj, locomotorSet, isHuman, i, j, layer, iRadius, center, &adjustDest, groupDest, claims, plainFlight)) {
		// TheSuperHackers @bugfix stephanmeesters 15/06/2026 Destination adjustment always snaps to the nearest grid cell
		// even when no adjustment is necessary because there are no obstructions. For single units this adjustment
		// can be skipped in order to provide more accurate movement, which is especially noticeable for chinooks.
		const Bool singleUnit = obj && obj->getGroup() && obj->getGroup()->getCount() == 1;
		const Bool plainMove = separateMove ||
			(search == DestinationSearch::NearestInFirstRing && obj->getAI() && obj->getAI()->isPlainGroundMove());
		const Bool useExactDestination = PathfindReachRules::keepExactDestination(isHuman, singleUnit, plainMove, plainFlight);
		if (!useExactDestination) {
			*dest = adjustDest;
		}
		return true;
	}

	// TheSuperHackers @info Expanding counter-clockwise spiral search around center cell C. Each full lap walks right->up->left->down.
	// After every pair of directions (right+up, then left+down) length of the segment grows by 1.
	//
	//    <------  12
	//    4  3  2  11
	//    5  C  1  10
	//    6  7  8  9
	//
	Int limit = TheGlobalData->m_maxCellsAdjustDestination;
	Int segmentLength = 1;
	const Bool isRetailRingSearch = separateMove || search == DestinationSearch::NearestInFirstRing;
	const Int noDistance = std::numeric_limits<Int>::max();
	const ICoord2D directions[4] = {
		{1, 0},
		{0, 1},
		{-1, 0},
		{0, -1}
	};
	while (limit>0) {
		Coord3D nearestDestination = *dest;
		Int nearestDistanceSquared = noDistance;
		for (Int dir = 0; dir < 4; dir++) {
			for (Int count = segmentLength; count>0; count--) {
				i+=directions[dir].x;
				j+=directions[dir].y;
				limit--;
				const Int dx = i - cell.x;
				const Int dy = j - cell.y;
				const Int distanceSquared = isRetailRingSearch ? dx * dx + dy * dy : 0;
				Coord3D candidate = *dest;
				if (distanceSquared < nearestDistanceSquared &&
					checkForAdjust(obj, locomotorSet, isHuman, i, j, layer, iRadius, center, &candidate, groupDest, claims, plainFlight)) {
					if (!isRetailRingSearch) {
						*dest = candidate;
						return true;
					}
					nearestDestination = candidate;
					nearestDistanceSquared = distanceSquared;
				}
			}
			if (dir & 1) {
				segmentLength++;
			}
		}
		if (nearestDistanceSquared != noDistance) {
			*dest = nearestDestination;
			return true;
		}
	}

	if (separateMove)
		return FALSE;

	if (claims)
	{
		std::fill(window.blocked.begin(), window.blocked.end(), 0);
		return checkForAdjust(obj, locomotorSet, isHuman, cell.x, cell.y, layer, iRadius, center, dest, nullptr, claims);
	}

	if (groupDest) {
		// Didn't work, so just do simple adjust.
		return adjustDestination(obj, locomotorSet, dest, nullptr, search);
	}
	return false;
}

Bool Pathfinder::checkForTarget(const Object *obj, 	Int cellX, Int cellY, const Weapon *weapon,
																const Object *victim, const Coord3D *victimPos,
																Int iRadius, Bool center,Coord3D *dest)
{
	Coord3D adjustDest;
	if (checkDestination(obj, cellX, cellY, LAYER_GROUND, iRadius, center)) {
		adjustCoordToCell(cellX, cellY,  restsInCellCenter(obj, center), adjustDest, LAYER_GROUND);
		if (weapon->isGoalPosWithinAttackRange( obj, &adjustDest, victim, victimPos ))	{
			*dest = adjustDest;
			return true;
		}
	}
	return false;
}

/**
 * Find an unoccupied spot for a unit to move to that can fire at victim.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustTargetDestination(const Object *obj, const Object *target, const Coord3D *targetPos,
																				 const Weapon *weapon, Coord3D *dest)
{
	Int iRadius;
	Bool center;
	getRadiusAndCenter(obj, iRadius, center);
	ICoord2D cell;
	Coord3D adjustDest = *dest;
	if (!restsInCellCenter(obj, center)) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &cell )) {
		return false; // outside of bounds.
	}

	Int limit = TheGlobalData->m_maxCellsAdjustTargetDestination;
	Int i, j;
	i = cell.x;
	j = cell.y;
	if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
		return true;
	}

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForTarget(obj, i,j, weapon, target, targetPos, iRadius, center, dest)) {
				return true;
			}
		}
		delta++;
	}
	return false;
}

Bool Pathfinder::checkForPossible(Bool isCrusher, Int fromZone,  Bool center, const LocomotorSet& locomotorSet,
																	Int cellX, Int cellY, PathfindLayerEnum layer, Coord3D *dest, Bool startingInObstacle)
{
	PathfindCell *goalCell = getCell(layer, cellX, cellY);
	if (!goalCell) return false;
	if (IS_IMPASSABLE(goalCell->getType())) return false;
	Int zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());
	if (startingInObstacle) {
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	if (fromZone==zone2) {
		adjustCoordToCell(cellX, cellY,  center, *dest, layer);
		return true;
	}
	return false;
}

/**
 * Find a pathable spot near the destination.
 * Returns false if there are no spots available within a reasonable radius.
 */
Bool Pathfinder::adjustToPossibleDestination(Object *obj, const LocomotorSet& locomotorSet,
																						 Coord3D *dest)
{
	Int radius;
	Bool center;
	getRadiusAndCenter(obj, radius, center);
	ICoord2D goalCellNdx;
	Coord3D adjustDest = *dest;
	if (!restsInCellCenter(obj, center)) {
		adjustDest.x += PATHFIND_CELL_SIZE_F/2;
		adjustDest.y += PATHFIND_CELL_SIZE_F/2;
	}
	if (worldToCell( &adjustDest, &goalCellNdx )) {
		return false; // outside of bounds.
	}

	// determine goal cell
	PathfindCell *goalCell;
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(dest);

	goalCell = getCell(destinationLayer, goalCellNdx.x, goalCellNdx.y);


	Coord3D from = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&from, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer, &from );
	if (parentCell == nullptr) {
		return false;
	}

	Int zone1, zone2;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone());
	Bool isObstacle = false;
	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE)	{
		isObstacle = true;
	}
	if (isObstacle) {
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1);
	}

	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());

	if (zone1 == zone2) {
		if (checkDestination(obj, goalCellNdx.x, goalCellNdx.y, destinationLayer, radius, center)) {
			return true;
		}
	}

	Int limit = TheGlobalData->m_maxCellsAdjustToPossibleDestination;
	Int i, j;
	i = goalCellNdx.x;
	j = goalCellNdx.y;

	Int delta=1;
	Int count;
	while (limit>0) {
		for (count = delta; count>0; count--) {
			i++;
			limit--;
			if (checkForPossible(isCrusher, zone1, restsInCellCenter(obj, center), locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j++;
			limit--;
			if (checkForPossible(isCrusher, zone1, restsInCellCenter(obj, center), locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
		for (count = delta; count>0; count--) {
			i--;
			limit--;
			if (checkForPossible(isCrusher, zone1, restsInCellCenter(obj, center), locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		for (count = delta; count>0; count--) {
			j--;
			limit--;
			if (checkForPossible(isCrusher, zone1, restsInCellCenter(obj, center), locomotorSet, i,j, destinationLayer, dest, isObstacle)) {
				if (checkDestination(obj, i, j, destinationLayer, radius, center)) {
					return true;
				}
			}
		}
		delta++;
	}
	return false;
}


/**
 * Queues an object to do a pathfind.
 * It will call the object's ai update->doPathfind() during processPathfindQueue().
 */
Bool Pathfinder::queueForPath(ObjectID id)
{
#ifdef DEBUG_LOGGING
	{
		Object *tmpObj = TheGameLogic->findObjectByID(id);
		if (tmpObj) {
			AIUpdateInterface *tmpAI = tmpObj->getAIUpdateInterface();
			if (tmpAI) {
				const Coord3D* pos = tmpAI->friend_getRequestedDestination();
				DEBUG_ASSERTLOG(pos->x != 0.0 && pos->y != 0.0, ("Queueing pathfind to (0, 0), usually a bug. (Unit Name: '%s', Type: '%s')", tmpObj->getName().str(), tmpObj->getTemplate()->getName().str()));
			}
		}
	}
#endif

	/* Check & see if we are already queued. */
	Int slot = m_queuePRHead;
	while (slot != m_queuePRTail) {
		if (m_queuedPathfindRequests[slot] == id) {
			return true;
		}
		slot++;
		if (slot >= PATHFIND_QUEUE_LEN) {
			slot = 0;
		}
	}

	// Tail is the first available slot.
	Int nextSlot = m_queuePRTail+1;
	if (nextSlot >= PATHFIND_QUEUE_LEN) {
		nextSlot = 0;
	}
	if (nextSlot==m_queuePRHead) {
		DEBUG_CRASH(("Ran out of pathfind queue slots."));
		return false;
	}
	m_queuedPathfindRequests[m_queuePRTail] = id;
	m_queuePRTail = nextSlot;
	return true;
}

#if defined(RTS_DEBUG)
void Pathfinder::doDebugIcons() {
	const Int FRAMES_TO_SHOW_OBSTACLES = 100;
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	// render AI debug information
	if (TheGlobalData->m_debugAI!=AI_DEBUG_CELLS && TheGlobalData->m_debugAI!=AI_DEBUG_TERRAIN) {
		return;
	}

		RGBColor color;
		color.red = color.green = color.blue = 0;
		addIcon(nullptr, 0, 0, color);	 // clear.
		Coord3D topLeftCorner;
		Bool showCells = TheGlobalData->m_debugAI==AI_DEBUG_CELLS;
		Int i;
		for (i=0; i<=LAYER_LAST; i++) {
			m_layers[i].doDebugIcons();
		}
		if (!showCells)	{
			frameToShowObstacles = TheGameLogic->getFrame()+FRAMES_TO_SHOW_OBSTACLES;
			//return;
		}
		// show the pathfind grid
		for( int j=0; j<getExtent()->y; j++ )
		{
			topLeftCorner.y = (Real)j * PATHFIND_CELL_SIZE_F;

			for( int i=0; i<getExtent()->x; i++ )
			{
				topLeftCorner.x = (Real)i * PATHFIND_CELL_SIZE_F;

				color.red = color.green = color.blue = 0;
				Bool empty = true;

				const PathfindCell *cell = TheAI->pathfinder()->getCell( LAYER_GROUND, i, j );
				if (cell)
				{
					switch (cell->getType())
					{
						case PathfindCell::CELL_CLIFF:
							color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_BRIDGE_IMPASSABLE:
							color.blue = color.red = 1;
							empty = false;
							break;
						case PathfindCell::CELL_IMPASSABLE:
							color.green = 1;
							empty = false;
							break;

						case PathfindCell::CELL_WATER:
							color.blue = 1;
							empty = false;
							break;

						case PathfindCell::CELL_DEEP_WATER:
							color = RGBColor{0.0f, 0.0f, 1.0f};
							empty = false;
							break;

						case PathfindCell::CELL_RUBBLE:
							color.red = 1;
							color.green = 0.5;
							empty = false;
							break;

						case PathfindCell::CELL_OBSTACLE:
							color.red = color.green = 1;
							empty = false;
							break;
						default:
							if (cell->getPinched()) {
								color.blue = color.green = 0.7f;
								empty = false;
							}
							break;
					}
				}
				if (showCells) {
					empty = true;
					color.red = color.green = color.blue = 0;
					if (empty && cell) {
						if (cell->getFlags()!=PathfindCell::NO_UNITS) {
							empty = false;
							if (cell->getFlags() == PathfindCell::UNIT_GOAL) {
								color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED) {
								color.green = color.blue = color.red = 1;
							}	else if (cell->getFlags() == PathfindCell::UNIT_PRESENT_MOVING) {
								color.green = 1;
							}	else {
								color.green = color.red = 1;
							}
						}
						if (cell->isAircraftGoal()) {
							empty = false;
							color.red = 0;
							color.green = color.blue = 1;
						}
					}
				}
				if (!empty) {
					Coord3D loc;
					loc.x = topLeftCorner.x + PATHFIND_CELL_SIZE_F/2.0f;
					loc.y = topLeftCorner.y + PATHFIND_CELL_SIZE_F/2.0f;
					loc.z = TheTerrainLogic->getGroundHeight(loc.x , loc.y);
					addIcon(&loc, PATHFIND_CELL_SIZE_F*0.8f, FRAMES_TO_SHOW_OBSTACLES-1, color);
				}
			}

	}
}
#endif


//-------------------------------------------------------------------------------------------------
/**
 * Create an aircraft path.  Just jogs around tall buildings marked with KINDOF_AIRCRAFT_PATH_AROUND.
 */
Path *Pathfinder::getAircraftPath( const Object *obj, const Coord3D *to )
{
	if (FeatureFence::enabled() && obj)
		FeatureFence::note(FeatureFence::FenceEvent::Path, obj->getID(), INVALID_ID, to);
	// for now, quick path objects don't pathfind, generally airborne units
	// build a trivial one-node path containing destination, then avoid buildings.
	Path *thePath = newInstance(Path);
	const AIUpdateInterface *ai = obj->getAI();

	Bool checkClips = false;
	if (ai && ai->getCurLocomotor()) {
		if (ai->getCurLocomotor()->getAppearance() == LOCO_WINGS) {
			checkClips = true;
		}
	}

	Real radius = 100;
	Coord3D adjDest = *to;
	if (checkClips) {
		circleClipsTallBuilding(obj->getPosition(), to, radius, INVALID_ID, &adjDest);
	}
	thePath->prependNode(&adjDest, LAYER_GROUND);
	Coord3D pos = *obj->getPosition();
	pos.z = to->z;
	thePath->prependNode( &pos, LAYER_GROUND );
	Int limit = 20;
	PathNode *curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		Coord3D newPos1, newPos2, newPos3;
		if (segmentIntersectsTallBuilding(curNode, curNode->getNext(), INVALID_ID, &newPos1, &newPos2, &newPos3)) {
			PathNode *newNode3 = newInstance(PathNode);
			newNode3->setPosition( &newPos3 );
			newNode3->setLayer(LAYER_GROUND);
			curNode->append(newNode3);
			PathNode *newNode2 = newInstance(PathNode);
			newNode2->setPosition( &newPos2 );
			newNode2->setLayer(LAYER_GROUND);
			curNode->append(newNode2);
			PathNode *newNode1 = newInstance(PathNode);
			newNode1->setPosition( &newPos1 );
			newNode1->setLayer(LAYER_GROUND);
			curNode->append(newNode1);
			curNode = newNode2;
		}
		curNode = curNode->getNext();
		limit--;
		if (limit<0) break;
	}

	curNode = thePath->getFirstNode();
	while (curNode && curNode->getNext()) {
		curNode->setNextOptimized(curNode->getNext());
		curNode = curNode->getNext();
	}
	thePath->markOptimized();
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
		TheAI->pathfinder()->setDebugPath(thePath);
	}

	return thePath;
}


static IRegion2D currentLogicalPathfindExtent()
{
	Region3D extent;
	TheTerrainLogic->getExtent(&extent);
	IRegion2D bounds;
	bounds.lo.x = REAL_TO_INT_FLOOR(extent.lo.x / PATHFIND_CELL_SIZE_F);
	bounds.lo.y = REAL_TO_INT_FLOOR(extent.lo.y / PATHFIND_CELL_SIZE_F);
	bounds.hi.x = REAL_TO_INT_FLOOR(extent.hi.x / PATHFIND_CELL_SIZE_F) - 1;
	bounds.hi.y = REAL_TO_INT_FLOOR(extent.hi.y / PATHFIND_CELL_SIZE_F) - 1;
	return bounds;
}

/**
 * Process some path requests in the pathfind queue.
 */
//DECLARE_PERF_TIMER(processPathfindQueue)
void Pathfinder::processPathfindQueue()
{
	//USE_PERF_TIMER(processPathfindQueue)
	if (!m_isMapReady) {
		return;
	}
#ifdef DEBUG_QPF
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
	__int64 startTime64;
	double timeToUpdate=0.0f;
	__int64 endTime64,freq64;
	QueryPerformanceFrequency((LARGE_INTEGER *)&freq64);
	QueryPerformanceCounter((LARGE_INTEGER *)&startTime64);
#endif
#endif

	if (m_zoneManager.needToCalculateZones()) {
		m_zoneManager.calculateZones(m_map, m_layers, m_extent);
		return;
	}

	m_logicalExtent = currentLogicalPathfindExtent();

	m_cumulativeCellsAllocated = 0;	// Number of pathfind cells examined.
	Int pathsFound = 0;
	const Int maxCellsPerFrame = TheGlobalData->m_maxPathfindCellsPerFrame * (BaseFps / LOGICFRAMES_PER_SECOND);
	while (m_cumulativeCellsAllocated < maxCellsPerFrame &&
		m_queuePRTail!=m_queuePRHead) {
		Object *obj = TheGameLogic->findObjectByID(m_queuedPathfindRequests[m_queuePRHead]);
		m_queuedPathfindRequests[m_queuePRHead] = INVALID_ID;
		if (obj) {
			AIUpdateInterface *ai = obj->getAIUpdateInterface();
			if (ai) {
				ai->doPathfind(this);
				pathsFound++;
			}
		}
		m_queuePRHead = m_queuePRHead+1;
		if (m_queuePRHead >= PATHFIND_QUEUE_LEN) {
			m_queuePRHead = 0;
		}
	}
	if (pathsFound > 0) {
		PROFILER_PLOT("PathfindCells", (double)m_cumulativeCellsAllocated);
		PROFILER_PLOT("PathfindPaths", (double)pathsFound);
	}
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PathRequests, static_cast<std::uint32_t>(pathsFound));
	RetailLogicBenchmark::count(RetailLogicBenchmark::Counter::PathCells, static_cast<std::uint32_t>(m_cumulativeCellsAllocated));
#ifdef DEBUG_QPF
	if (pathsFound>0) {
#ifdef DEBUG_LOGGING
		QueryPerformanceCounter((LARGE_INTEGER *)&endTime64);
		timeToUpdate = ((double)(endTime64-startTime64) / (double)(freq64));
		if (timeToUpdate>0.01f)
		{
			DEBUG_LOG(("%d Pathfind queue: %d paths, %d cells --", TheGameLogic->getFrame(), pathsFound, m_cumulativeCellsAllocated));
			DEBUG_LOG(("time %f (%f)", timeToUpdate, (::GetTickCount()-startTimeMS)/1000.0f));
		}
#endif
	}	
#endif
#if defined(RTS_DEBUG)
	doDebugIcons();
#endif

}


void Pathfinder::checkChangeLayers(PathfindCell *parentCell)
{
	if (parentCell->getConnectLayer() == LAYER_INVALID)
		return;

	ICoord2D newCellCoord = { parentCell->getXIndex(), parentCell->getYIndex() };
	PathfindCell *newCell = getCell(parentCell->getConnectLayer(), newCellCoord.x, newCellCoord.y );

	if (!newCell) {
		DEBUG_CRASH(("Couldn't find cell."));
		return;
	}

	// already on one of the lists
	if (newCell->hasInfo() && (newCell->getOpen() || newCell->getClosed())) {
		return;
	}

	if (!newCell->allocateInfo(newCellCoord)) {
		// Out of cells for pathing...
		return;
	}
	// compute cost of path thus far
	// keep track of path we're building - point back to cell we moved here from
	newCell->setParentCell(parentCell) ;
	// store cost of this path
	newCell->setCostSoFar(parentCell->getCostSoFar()); // same as parent cost
	newCell->setTotalCost(parentCell->getTotalCost());
	// insert newCell in open list such that open list is sorted, smallest total path cost first
	newCell->putOnSortedOpenList( m_openList );
}

void Pathfinder::checkScaleWallTransitions(PathfindCell* parentCell, PathfindCell* goalCell,
	const LocomotorSet& locomotorSet, Bool isHuman, Bool centerInCell, Int radius, const Object* obj)
{
	if (!locomotorSet.canScaleWalls(obj) || m_layers[LAYER_WALL].isUnused())
		return;

	const PathfindLayerEnum parentLayer = parentCell->getLayer();
	if (parentLayer != LAYER_GROUND && parentLayer != LAYER_WALL)
		return;

	const Int x = parentCell->getXIndex();
	const Int y = parentCell->getYIndex();
	const Bool ascending = parentLayer == LAYER_GROUND;
	if (!ascending && !m_map[x][y].isScalableObstacle())
		return;

	const PathfindLayerEnum targetLayer = ascending ? LAYER_WALL : LAYER_GROUND;
	const Bool isCrusher = obj && obj->getCrusherLevel() > 0;
	const ICoord2D directions[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};
	for (const auto& direction : directions)
	{
		ICoord2D coord = {x + direction.x, y + direction.y};
		PathfindCell* target = getCell(targetLayer, coord.x, coord.y);
		if (!target || target->getLayer() != targetLayer || (isHuman && checkCellOutsideExtents(coord)))
			continue;

		if (ascending)
		{
			if (target->getType() != PathfindCell::CELL_CLEAR || !m_map[coord.x][coord.y].isScalableObstacle())
				continue;
		}
		else
		{
			const PathfindCell* top = m_layers[LAYER_WALL].getCell(coord.x, coord.y);
			if (top && top->getType() == PathfindCell::CELL_CLEAR)
				continue;
		}

		if (!validMovementPosition(isCrusher, locomotorSet.getValidSurfaces(), target, parentCell, obj))
			continue;

		TCheckMovementInfo info;
		info.cell = coord;
		info.layer = targetLayer;
		info.centerInCell = centerInCell;
		info.radius = radius;
		info.considerTransient = FALSE;
		info.acceptableSurfaces = locomotorSet.getValidSurfaces();
		if (!checkForMovement(obj, info) || info.enemyFixed)
			continue;

		const UnsignedInt cost = parentCell->getCostSoFar() + COST_ORTHOGONAL;
		if (target->hasInfo() && (target->getOpen() || target->getClosed()))
		{
			if (target->getCostSoFar() <= cost)
				continue;
			if (target->getClosed())
				target->removeFromClosedList(m_closedList);
			if (target->getOpen())
				target->removeFromOpenList(m_openList);
		}
		else if (!target->allocateInfo(coord))
		{
			continue;
		}

		target->setBlockedByAlly(FALSE);
		target->setParentCell(parentCell);
		target->setCostSoFar(cost);
		target->setTotalCost(cost + (goalCell ? target->costToGoal(goalCell) : 0));
		target->putOnSortedOpenList(m_openList);
	}
}

bool Pathfinder::checkCellOutsideExtents(ICoord2D& cell) {
	return 	cell.x < m_logicalExtent.lo.x ||
					cell.x > m_logicalExtent.hi.x ||
					cell.y < m_logicalExtent.lo.y ||
					cell.y > m_logicalExtent.hi.y;
}


struct ExamineCellsStruct
{
	Pathfinder					*thePathfinder;
	LocomotorSurfaceTypeMask surfaces;
	Bool								centerInCell;
	Bool								isHuman;
	Bool								isCrusher;
	Int									radius;
	const Object				*obj;
	PathfindCell				*goalCell;
	UnsignedInt64* remainingGoalProbes;
};

/*static*/ Int Pathfinder::examineCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ExamineCellsStruct* d = (ExamineCellsStruct*)userData;
	if (d->remainingGoalProbes)
	{
		if (*d->remainingGoalProbes == 0)
			return 1;
		--*d->remainingGoalProbes;
	}
	if (d->thePathfinder->m_isTunneling) return 1; // abort.
	if (from && to) {
			if (from->getWallHeightBand() && to->getLayer() != LAYER_WALL)
				return 1;
			if (!d->thePathfinder->validMovementPosition(d->isCrusher, d->surfaces, to, from, d->obj)) {
				return 1;
			}
			if ( (to->getLayer() == LAYER_GROUND) && !d->thePathfinder->m_zoneManager.isPassable(to_x, to_y) ) {
				return 1;
			}

			if (to->getPinched()) {
				return 1; // abort.
			}
			if (d->isHuman) {
				// check if new cell is in logical map.	(computer can move off logical map)
				if (to_x < d->thePathfinder->m_logicalExtent.lo.x) return 1; // abort
				if (to_y < d->thePathfinder->m_logicalExtent.lo.y) return 1; // abort
				if (to_x > d->thePathfinder->m_logicalExtent.hi.x) return 1; // abort
				if (to_y > d->thePathfinder->m_logicalExtent.hi.y) return 1; // abort
			}
			TCheckMovementInfo info;
			info.cell.x = to_x;
			info.cell.y = to_y;
			info.layer = from->getLayer();
			info.centerInCell = d->centerInCell;
			info.radius = d->radius;
			info.considerTransient = false;
			info.acceptableSurfaces = d->surfaces;
			if (!d->thePathfinder->checkForMovement(d->obj, info)) {
				return 1; //abort.
			}

			if (info.enemyFixed) {
				return 1; //abort.
			}

			if (info.allyFixedCount) {
				return 1; //abort.
			}

			UnsignedInt newCostSoFar = from->getCostSoFar() + 0.5f*COST_ORTHOGONAL;
			if (to->getType() == PathfindCell::CELL_CLIFF ) {
				return 1;
			}

			ICoord2D newCellCoord;
			newCellCoord.x = to_x;
			newCellCoord.y = to_y;

			if (!to->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
 				return 1;
			}
			to->setBlockedByAlly(false);
			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if ( to->hasInfo() && (to->getOpen() || to->getClosed()) )
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (to->getCostSoFar() <= newCostSoFar)
					return 0; // keep going.
			}

			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// if to was on closed list, remove it from the list
			if (to->getClosed())
				to->removeFromClosedList( d->thePathfinder->m_closedList );

			// if the to was already on the open list, remove it so it can be re-inserted in order
			if (to->getOpen())
				to->removeFromOpenList( d->thePathfinder->m_openList );

			// insert to in open list such that open list is sorted, smallest total path cost first
			to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}


Int Pathfinder::examineNeighboringCells(PathfindCell *parentCell, PathfindCell *goalCell, const LocomotorSet& locomotorSet,
																				 Bool isHuman, Bool centerInCell, Int radius, const ICoord2D &startCellNdx,
																				 const Object *obj, Int attackDistance, UnsignedInt64* remainingGoalProbes)
{
		Bool canPathThroughUnits = false;
		if (obj && obj->getAIUpdateInterface()) {
			canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
		}
		Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
		const LocomotorSurfaceTypeMask surfaces = routingSurfaces(locomotorSet, obj);
		if (attackDistance==NO_ATTACK && !m_isTunneling && !locomotorSet.isDownhillOnly() && goalCell) {
			ExamineCellsStruct info;
			info.thePathfinder = this;
			info.surfaces = surfaces;
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.obj = obj;
			info.isHuman = isHuman;
			info.isCrusher = isCrusher;
			info.goalCell = goalCell;
			info.remainingGoalProbes = remainingGoalProbes;
			ICoord2D start, end;
			start.x = parentCell->getXIndex();
			start.y = parentCell->getYIndex();
			end.x = goalCell->getXIndex();
			end.y = goalCell->getYIndex();
			iterateCellsAlongLine(start, end, parentCell->getLayer(), examineCellsCallback, &info);
		}

		Int cellCount = 0;
		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		UnsignedInt newCostSoFar = 0;

		Coord3D fromPos;
		fromPos.x = parentCell->getXIndex() * PATHFIND_CELL_SIZE_F ;
		fromPos.y = parentCell->getYIndex() * PATHFIND_CELL_SIZE_F ;
		fromPos.z = TheTerrainLogic->getGroundHeight(fromPos.x , fromPos.y);

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (!newCell || crossesWallHeightBand(parentCell, newCell) ||
				(parentCell->getWallHeightBand() && newCell->getLayer() != LAYER_WALL) || isBlockedForHuman(*newCell, obj))
				continue;

			Bool notZonePassable = false;
			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				notZonePassable = true;
			}

			// check if new cell is in logical map.	(computer can move off logical map)
			if (isHuman && checkCellOutsideExtents(newCellCoord))
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if ( newCell->hasInfo() && (newCell->getOpen() || newCell->getClosed()) )
				continue;

			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			// do the gravity check here
			if ( locomotorSet.isDownhillOnly() )
			{
				Coord3D toPos;
				toPos.x = newCellCoord.x * PATHFIND_CELL_SIZE_F ;
				toPos.y = newCellCoord.y * PATHFIND_CELL_SIZE_F ;
				toPos.z = TheTerrainLogic->getGroundHeight(toPos.x , toPos.y);

				if ( fromPos.z < toPos.z )
					continue;
			}

			Bool movementValid = validMovementPosition(isCrusher, surfaces, newCell, parentCell, obj);
			Bool dozerHack = false;
			if (!movementValid && obj->isKindOf(KINDOF_DOZER) && newCell->getType() == PathfindCell::CELL_OBSTACLE) {
				Object* obstacle = TheGameLogic->findObjectByID(newCell->getObstacleID());
				if (obstacle && newCell->isSoleObstacle(obstacle->getID()) && obj->getRelationship(obstacle) != ENEMIES) {
					movementValid = true;
					dozerHack = true;
				}
			}

			if (!movementValid && !m_isTunneling) {
				continue;
			}

			if (!dozerHack)
				neighborFlags[i] = true;

			TCheckMovementInfo info;
			info.cell = newCellCoord;
			info.layer = parentCell->getLayer();
			info.centerInCell = centerInCell;
			info.radius = radius;
			info.considerTransient = false;
			info.acceptableSurfaces = surfaces;
			Int dx = newCellCoord.x-startCellNdx.x;
			Int dy = newCellCoord.y-startCellNdx.y;
			if (dx<0) dx = -dx;
			if (dy<0) dy = -dy;
			if (dx>1+radius) info.considerTransient = false;
			if (dy>1+radius) info.considerTransient = false;
			ICoord2D previousCell;
			previousCell.x = parentCell->getXIndex();
			previousCell.y = parentCell->getYIndex();
			info.previousCell = &previousCell;
			if (!checkForMovement(obj, info) || info.enemyFixed) {
				if (!m_isTunneling) {
					continue;
				}
				movementValid = false;
			}

			if (movementValid && !newCell->getPinched()) {
				//Note to self - only turn off tunneling after check for movement.jba.
				m_isTunneling = false;
			}

			if (!newCell->hasInfo()) {
				if (!newCell->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					return cellCount;
				}
				cellCount++;
			}

			newCostSoFar = newCell->costSoFar( parentCell );
			newCostSoFar += occupantCost(info, dx, dy, goalCell && attackDistance != NO_ATTACK);

			if (newCell->getType() == PathfindCell::CELL_CLIFF && !newCell->getPinched() ) {
				Coord3D toPos;
				toPos.x = newCellCoord.x * PATHFIND_CELL_SIZE_F ;
				toPos.y = newCellCoord.y * PATHFIND_CELL_SIZE_F ;
				toPos.z = TheTerrainLogic->getGroundHeight(toPos.x , toPos.y);

				if ( fabs(fromPos.z - toPos.z)<PATHFIND_CELL_SIZE_F) {
					newCostSoFar += 7*COST_DIAGONAL;
				}
			} else if (newCell->getPinched()) {
				newCostSoFar += COST_ORTHOGONAL;
			}

			newCell->setBlockedByAlly(info.allyFixedCount > 0 && !canPathThroughUnits);

			Int costRemaining = 0;
			if (goalCell) {
				if (attackDistance == NO_ATTACK)  {
					costRemaining = newCell->costToGoal( goalCell );
				}	else {
					dx = newCellCoord.x - goalCell->getXIndex();
					dy = newCellCoord.y - goalCell->getYIndex();
					costRemaining = COST_ORTHOGONAL*WWMath::SqrtOrigin((float)(dx*dx + dy*dy));
					costRemaining -= attackDistance/2;
					if (costRemaining<0)
						costRemaining=0;
				}
			}

			if (notZonePassable) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}

			if (newCell->getType() == PathfindCell::CELL_OBSTACLE && !isPassableGateCell(newCell, obj) &&
				!canTraverseScalableObstacle(newCell, surfaces, obj)) {
				newCostSoFar += 100*COST_ORTHOGONAL;
			}

			if (m_isTunneling) {
				if (!validMovementPosition(isCrusher, surfaces, newCell, parentCell, obj)) {
					newCostSoFar += 10*COST_ORTHOGONAL;
				}
			}

			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			if (m_isTunneling) {
				costRemaining = 0; // find the closest valid cell.
			}
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	return cellCount;
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo, const Coord3D* contactTravel)
{
	if (FeatureFence::enabled() && obj)
		FeatureFence::note(FeatureFence::FenceEvent::Path, obj->getID(), INVALID_ID, rawTo);
	if (!clientSafeQuickDoesPathExist(locomotorSet, from, rawTo, obj) &&
		!GateOpenAndCloseBehavior::couldConnect(obj)) {
		return nullptr;
	}
	return internalFindPath(obj, locomotorSet, from, rawTo, contactTravel);
}

void Pathfinder::markPassableBlocks(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
	const Coord3D *to, Bool isHuman)
{
	if (locomotorSet.canScaleWalls(obj)) {
		m_zoneManager.setAllPassable();
		return;
	}
	m_zoneManager.clearPassableFlags();
	Path* hierarchicalPath = findHierarchicalPath(isHuman, locomotorSet, from, to, false);
	if (hierarchicalPath)
		deleteInstance(hierarchicalPath);
	else
		m_zoneManager.setAllPassable();
}

struct Pathfinder::RouteSearch
{
	BlockRoute::Search blocks;
	CellRoute::Search cells;
	RouteMapView::Cache cache;
	std::vector<RouteGrid::Cell> kept;
};

struct Pathfinder::RouteGround
{
	Pathfinder& finder;
	const Object* mover;
	LocomotorSurfaceTypeMask surfaces;
	const PathfindCell* startCell;
	Bool isHuman;
	Bool isCrusher;
	Bool passesUnits;
	const Object* target;

	static const Object* targetOf(const AIUpdateInterface& ai)
	{
		const auto* hordeAI = dynamic_cast<const HordeAIUpdate*>(&ai);
		const Object* victim = hordeAI ? hordeAI->getAttackTarget() : ai.getCurrentVictim();
		const Object* horde = victim ? hordeOf(victim) : nullptr;
		return horde ? horde : victim;
	}

	bool targets(const Object* unit) const
	{
		return target && (unit == target || isSameHorde(target, unit));
	}

	int width() const { return finder.m_extent.hi.x + 1; }
	int height() const { return finder.m_extent.hi.y + 1; }

	bool closed(RouteGrid::Cell at) const
	{
		PathfindCell* cell = finder.getCell(LAYER_GROUND, at.x, at.y);
		ICoord2D index = {at.x, at.y};
		return !cell || (isHuman && finder.checkCellOutsideExtents(index)) ||
			!finder.validMovementPosition(isCrusher, surfaces, cell, const_cast<PathfindCell*>(startCell), mover);
	}

	bool obstacle(RouteGrid::Cell at) const
	{
		const PathfindCell* cell = finder.getCell(LAYER_GROUND, at.x, at.y);
		return cell && cell->getType() == PathfindCell::CELL_OBSTACLE;
	}

	bool atRest(RouteGrid::Cell at) const
	{
		const PathfindCell* cell = finder.getCell(LAYER_GROUND, at.x, at.y);
		return cell && cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED;
	}

	Object* occupant(RouteGrid::Cell at) const
	{
		const PathfindCell* cell = finder.getCell(LAYER_GROUND, at.x, at.y);
		return cell ? otherUnit(cell->getPosUnit()) : nullptr;
	}

	Object* otherUnit(ObjectID id) const
	{
		if (passesUnits)
			return nullptr;
		if (id == mover->getID() || id == mover->getAI()->getIgnoredObstacleID())
			return nullptr;
		Object* unit = TheGameLogic->findObjectByID(id);
		return unit && !isSameHorde(mover, unit) ? unit : nullptr;
	}

	static const Object* hordeOf(const Object* unit)
	{
		const Object* container = unit->getContainedBy();
		const Object* horde = container && HordeContain::get(container) ? container : unit;
		return horde->isKindOf(KINDOF_HORDE) || HordeContain::isHordeMember(horde) ? horde : nullptr;
	}

	bool ownHorde(RouteGrid::Cell at) const
	{
		const Object* unit = atRest(at) ? occupant(at) : nullptr;
		if (!unit || mover->getRelationship(unit) != ALLIES)
			return false;
		const Object* horde = hordeOf(unit);
		if (!horde)
			return false;
		const AIUpdateInterface* ai = horde->getAI();
		return !ai || RouteMapView::hordeStands(ai->isWaitingForPath() != FALSE, ai->isMoving() != FALSE);
	}

	bool ownIdleSingle(RouteGrid::Cell at) const
	{
		const PathfindCell* cell = finder.getCell(LAYER_GROUND, at.x, at.y);
		if (!cell)
			return false;
		const auto holds = [&](const Object* unit) {
			if (!unit)
				return false;
			const Player* owner = unit->getControllingPlayer();
			const AIUpdateInterface* ai = unit->getAI();
			return RouteMapView::holdsAsIdleSingle({owner && owner == mover->getControllingPlayer(), hordeOf(unit) != nullptr,
				!ai || ai->isIdle(), ai && ai->isWaitingForPath(), ai && ai->isMoving()});
		};
		const auto standsHere = [&](const Object* unit) {
			const AIUpdateInterface* ai = unit->getAI();
			if (!ai || unit->getLayer() != LAYER_GROUND)
				return false;
			Int radius;
			Bool centerInCell;
			finder.getRadiusAndCenter(unit, radius, centerInCell);
			const ICoord2D& center = *ai->getCurPathfindCell();
			return RouteMapView::standsOn({radius, centerInCell != FALSE}, {center.x, center.y}, at);
		};
		return RouteMapView::idleUnitOnCell<const Object*>(otherUnit(cell->getPosUnit()), otherUnit(cell->getGoalUnit()),
			standsHere, holds);
	}

	bool enemy(RouteGrid::Cell at) const
	{
		Object* unit = occupant(at);
		return unit && mover->getRelationship(unit) != ALLIES &&
			RouteMapView::enemyHolds(atRest(at), hordeOf(unit) != nullptr, targets(unit)) && !mayRunOver(mover, unit);
	}
};

Path *Pathfinder::findSearchedRoute( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from, const ICoord2D& start,
	const ICoord2D& goalIndex, PathfindLayerEnum goalLayer, Bool centerInCell, Int radius, const Coord3D* contactTravel,
	const FiringCell* firing )
{
	AIUpdateInterface* ai = obj ? obj->getAI() : nullptr;
	if (!ai)
		return nullptr;

	Bool bridgesStanding = false;
	for (Int layer = LAYER_GROUND + 1; layer < LAYER_WALL; ++layer)
		bridgesStanding = bridgesStanding || (!m_layers[layer].isUnused() && !m_layers[layer].isDestroyed());

	const LocomotorSurfaceTypeMask surfaces = routingSurfaces(locomotorSet, obj);
	const Bool horde = obj->isKindOf(KINDOF_HORDE);
	const RouteMapView::Traveller traveller = {
		{radius, centerInCell != FALSE}, horde != FALSE,
		(surfaces & LOCOMOTORSURFACE_GROUND) &&
			!(surfaces & (LOCOMOTORSURFACE_WATER | LOCOMOTORSURFACE_CLIFF | LOCOMOTORSURFACE_AIR | LOCOMOTORSURFACE_DEEP_WATER)) &&
			!locomotorSet.isDownhillOnly(),
		!ai->isDoingGroundMovement(), locomotorSet.canScaleWalls(obj) != FALSE, obj->getLayer() == LAYER_GROUND,
		goalLayer == LAYER_GROUND, m_isTunneling != FALSE, bridgesStanding != FALSE};
	if (!RouteMapView::takesRouteSearch(traveller))
		return nullptr;

	if (!m_routeSearch)
		m_routeSearch = std::make_unique<RouteSearch>();
	const Bool isHuman = !obj->getControllingPlayer() || obj->getControllingPlayer()->getPlayerType() != PLAYER_COMPUTER;
	const RouteGround ground = {*this, obj, surfaces, getCell(LAYER_GROUND, start.x, start.y), isHuman,
		obj->getCrusherLevel() > 0, ai->canPathThroughUnits(), RouteGround::targetOf(*ai)};
	const RouteMapView::View view(ground, m_routeSearch->cache);
	const CellRoute::Mover mover = {*RouteMapView::searchedBody(traveller.body, traveller.horde), traveller.horde};
	const RouteGrid::Cell first = {start.x, start.y};
	const RouteGrid::Cell goal = {goalIndex.x, goalIndex.y};
	if (firing ? !RouteMapView::takesFiringSearch(view, goal, {firing->entry.x, firing->entry.y}, firing->victimIsBuilding != FALSE) : view.solid(goal))
		return nullptr;

	RouteGrid::Cell end = goal;
	RouteGrid::Cell ordered = goal;
	HordeAIUpdate* hordeAI = m_forWalker ? dynamic_cast<HordeAIUpdate*>(ai) : nullptr;
	Coord3D goalPosition;
	adjustCoordToCell(goal.x, goal.y, restsInCellCenter(obj, centerInCell), goalPosition, LAYER_GROUND);
	if (hordeAI)
	{
		const LogicRate::RestOffset rest = hordeAI->restOffsetFor(goalPosition);
		const RouteGrid::Cell rested = {goal.x + static_cast<int>(rest.x / PATHFIND_CELL_SIZE_F),
			goal.y + static_cast<int>(rest.y / PATHFIND_CELL_SIZE_F)};
		if (rested != goal && RouteGrid::inBounds(view, rested) && !view.solid(rested))
		{
			end = rested;
			if (!hordeAI->searchesPastOrderedCell())
				ordered = rested;
		}
	}
	if (firing)
		ordered = {firing->entry.x, firing->entry.y};
	else if (!RouteGrid::inBounds(view, ordered))
		return nullptr;
	const auto& blocks = m_routeSearch->blocks.find(view, first, ordered, firing ? ordered : end,
		firing ? BlockRoute::kFiringCellPopLimit : BlockRoute::kNoPopLimit);
	const auto& cells = m_routeSearch->cells.findFirst(view, mover, first, end, blocks, [&](RouteGrid::Cell cell) {
		return firing ? cell != first && firing->accepts(cell.x, cell.y) : cell == end;
	});
	const Bool gaveUp = m_routeSearch->cells.gaveUp();
	if (cells.empty() || gaveUp)
		m_cumulativeCellsAllocated += m_routeSearch->cells.looked();
	if (!RouteMapView::answersWithSearchedWay(!cells.empty(), gaveUp != FALSE, m_forWalker != FALSE && !firing))
		return nullptr;
	std::vector<RouteGrid::Cell>& kept = m_routeSearch->kept;
	RouteStraightening::keptCells(view, mover, cells, kept);

	Path* path = newInstance(Path);
	std::vector<PathNode*> keptNodes(kept.size());
	std::size_t unmatched = kept.size();
	const std::size_t lowest = cells.size() > 1 ? 1 : 0;
	for (std::size_t i = cells.size(); i-- > lowest;)
	{
		Coord3D position;
		adjustCoordToCell(cells[i].x, cells[i].y, restsInCellCenter(obj, centerInCell), position, LAYER_GROUND);
		path->prependNode(&position, LAYER_GROUND);
		path->getFirstNode()->setCanOptimize(true);
		if (unmatched && cells[i] == kept[unmatched - 1])
			keptNodes[--unmatched] = path->getFirstNode();

		TCheckMovementInfo info;
		info.cell.x = cells[i].x;
		info.cell.y = cells[i].y;
		info.layer = LAYER_GROUND;
		info.centerInCell = centerInCell;
		info.radius = radius;
		info.considerTransient = false;
		info.acceptableSurfaces = surfaces;
		if (!ai->canPathThroughUnits() && checkForMovement(obj, info) && info.allyFixedCount > 0)
			path->setBlockedByAlly(true);
	}
	if (from->x != path->getFirstNode()->getPosition()->x || from->y != path->getFirstNode()->getPosition()->y)
		path->prependNode(from, LAYER_GROUND);

	path->optimizeKept(obj, surfaces, keptNodes, false, contactTravel);
	m_wayCutShort = gaveUp;
	if (hordeAI && (gaveUp || end != goal))
	{
		m_restOrdered = gaveUp ? *path->getLastNode()->getPosition() : goalPosition;
		m_restEndSearched = TRUE;
	}
	return path;
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internalFindPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
													 const Coord3D *rawTo, const Coord3D* contactTravel)
{
	RetailLogicBenchmark::Scope benchmarkScope(RetailLogicBenchmark::Subsystem::Pathfinding);
	//CRCDEBUG_LOG(("Pathfinder::findPath()"));
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path..."));
#endif

#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool centerInCell = true;
	Int radius = 0;
	if (obj) {
		getRadiusAndCenter(obj, radius, centerInCell);
	}

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	if (!restsInCellCenter(obj, centerInCell)) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, to );
	if (goalCell == nullptr) {
		return nullptr;
	}

	ICoord2D cell;
	worldToCell( to, &cell );

	const Bool ignoreAllyGoals = obj && obj->getAI() && obj->getAI()->isPlainGroundMove();
	if (!checkDestination(obj, cell.x, cell.y, destinationLayer, radius, centerInCell, ignoreAllyGoals)) {
		return nullptr;
	}
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(&clipFrom, &startCellNdx);
	PathfindLayerEnum layer = LAYER_GROUND;
	if (obj) {
		layer = obj->getLayer();
	}
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == nullptr) {
		return nullptr;
	}

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}
	//
	// Determine if this pathfind is "tunneling" or not.
	// A tunneling pathfind starts from within an obstacle, and is allowed
	// to ignore obstacle cells until it reaches a cell that is no longer
	// classified as an obstacle.  At that point, the pathfind behaves normally.
	//
	const LocomotorSurfaceTypeMask surfaces = routingSurfaces(locomotorSet, obj);
	m_isTunneling = parentCell->getType() == PathfindCell::CELL_OBSTACLE && !isPassableGateCell(parentCell, obj) &&
		!canTraverseScalableObstacle(parentCell, surfaces, obj);

	Int zone1, zone2;
	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, goalCell->getZone());

	const Bool canScale = locomotorSet.canScaleWalls(obj);
	if (!canScale && ((layer == LAYER_WALL && zone1 == 0) || (destinationLayer == LAYER_WALL && zone2 == 0))) {
		{
			goalCell->releaseInfo();
			parentCell->releaseInfo();
		}
		return nullptr;
	}

	if (goalCell->isSoleObstacle(m_ignoreObstacleID) || m_isTunneling ||
		(zone1 != zone2 && layer == LAYER_GROUND && destinationLayer == LAYER_GROUND && GateOpenAndCloseBehavior::couldConnect(obj))) {
		// Use terrain zones instead of building zones, since we are moving into or out of a building.
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone2);
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), isCrusher, zone1);
	}

	//DEBUG_LOG(("Zones %d to %d", zone1, zone2));

	if (zone1 != zone2 && !canScale) {
		//DEBUG_LOG(("Intense Debug Info - Pathfind Zone screen failed-cannot reach desired location."));
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	// sanity check - if destination is invalid, can't path there
	if (!validMovementPosition( isCrusher, destinationLayer, locomotorSet, to ) && !isPassableGateCell(goalCell, obj))	{
		m_isTunneling = false;
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	// sanity check - if source is invalid, we have to cheat
	if (!validMovementPosition(isCrusher, surfaces, parentCell, nullptr, obj)) {
		// somehow we got to an impassable location.
		m_isTunneling = true;
	}

	if (Path* searched = findSearchedRoute(obj, locomotorSet, from, startCellNdx, {goalCell->getXIndex(), goalCell->getYIndex()},
			destinationLayer, centerInCell, radius,
			contactTravel))
	{
		m_isTunneling = false;
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return searched;
	}

	parentCell->releaseInfo();
	goalCell->releaseInfo();
	const Bool tunneling = m_isTunneling;
	markPassableBlocks(obj, locomotorSet, from, rawTo, isHuman);
	m_isTunneling = tunneling;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	Int cellCount = 0;
	UnsignedInt64 remainingGoalProbes = static_cast<UnsignedInt64>(TheGlobalData->m_maxCellsToExamineTowardsGoal) + 1;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
#ifdef INTENSE_DEBUG
			DEBUG_LOG(("internal find path SUCCESS..."));
			Int count = 0;
			if (cellCount>1000 && obj) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x from (%f,%f) to(%f, %f)", count, obj->getTemplate()->getName().str(), obj, from->x, from->y, to->x, to->y));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path", false);
			}
#endif
			if (show)
				debugShowSearch(true);

			m_isTunneling = false;
			// construct and return path
			Path* path = buildActualPath(obj, surfaces, from, goalCell, centerInCell, false, contactTravel);
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (static_cast<UnsignedInt>(cellCount) > TheGlobalData->m_maxCellsFindPathLimit)
			break;

		checkChangeLayers(parentCell);
		checkScaleWallTransitions(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, obj);

		cellCount += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK, &remainingGoalProbes);

	}

	// failure - goal cannot be reached
#if defined(RTS_DEBUG)
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("internal find path FAILURE..."));
#endif
	if (TheGlobalData->m_debugAI == AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = (Int)(WWMath::SqrtOrigin((float)(dx*dx+dy*dy))/(PATHFIND_CELL_SIZE_F/2));
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}

	if (obj) {
#ifdef DUMP_PERF_STATS
		TheGameLogic->incrementOverallFailedPathfinds();
#endif
#ifdef STATE_MACHINE_DEBUG
		if( obj->getAIUpdateInterface() )
		{
			DEBUG_LOG(("state %s", obj->getAIUpdateInterface()->getCurrentStateName().str()));
		}
#endif
	}
#endif

#ifdef DEBUG_LOGGING
	if (obj)
	{
		Bool valid;
		valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

		DEBUG_LOG(("%d Pathfind failed from (%f,%f) to (%f,%f), OV %d --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y, valid));
		DEBUG_LOG(("Unit '%s', time %f, cells %d", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f,cellCount));
	}
#endif

	m_isTunneling = false;
	cleanOpenAndClosedLists();
		parentCell->releaseInfo();
	goalCell->releaseInfo();
	return nullptr;
}

/**
 * Checks to see if there is enough path width at this cell for ground
 * movement.  Returns the width available.
 */
Int Pathfinder::clearCellForDiameter(Bool crusher, Int cellX, Int cellY, PathfindLayerEnum layer, Int pathDiameter)
{
	Int radius = pathDiameter/2;
	Int numCellsAbove = radius;
	if (radius==0) numCellsAbove++;
	Int i, j;
	Bool clear = true;
	Bool cutCorners = false;
	if (radius>1) {
		cutCorners = true;
		// We remove the outside corner cells from the check.
	}
	for (i=cellX-radius; i<cellX+numCellsAbove; i++) {
		Bool xMinOrMax = (i==cellX-radius) || (i==cellX+numCellsAbove-1);
		for (j=cellY-radius; j<cellY+numCellsAbove; j++) {
			Bool yMinOrMax = (j==cellY-radius) || (j==cellY+numCellsAbove-1);
			if (xMinOrMax && yMinOrMax && cutCorners) {
				continue; // this is an outside corner cell, and we are cutting corners. jba. :)
			}
			PathfindCell	*cell = getCell(layer, i, j);
			if (cell) {
				if (cell->getType() != PathfindCell::CELL_CLEAR) {
					if (cell->getType() == PathfindCell::CELL_OBSTACLE) {
						if (cell->isObstacleFence()) {
							if (!crusher) {
								clear = false;
							}
						} else {
							clear = false;
						}
					} else {
						clear = false;
					}
				}
				if (cell->getFlags() == PathfindCell::UNIT_PRESENT_FIXED && pathDiameter>=2) {
					Object *obj = TheGameLogic->findObjectByID(cell->getPosUnit());
					if (obj) {
						if (crusher) {
							if (obj->getCrushableLevel()>1) {
								clear = false;
							}
						} else {
							if (obj->getCrushableLevel()>0) {
								clear = false;
							}
						}
					}
				}
			} else {
				return false; // off the map.
			}
			if (!clear) break;
		}
	}
	if (clear) {
		if (radius==0) return 1;
		return 2*radius;
	}
	if (pathDiameter < 2) return 0;
	return clearCellForDiameter(crusher, cellX, cellY, layer, pathDiameter-2);
}

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildGroundPath(Bool isCrusher, const Coord3D *fromPos, PathfindCell *goalCell, Bool center, Int pathDiameter )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, center);

	// cleanup the path by checking line of sight
	path->optimizeGroundPath( isCrusher, pathDiameter );


#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		PathNode *node = path->getFirstNode();
		for( ; node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}

/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildHierarchicalPath( const Coord3D *fromPos, PathfindCell *goalCell )
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildHierarchicalPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	prependCells(path, fromPos, goalCell, true);

	// Expand the hierarchical path around the starting point. jba [8/24/2003]
	// This allows the unit to get around friendly units that may be near it.
	Coord3D pos = *path->getFirstNode()->getPosition();
	Coord3D minPos = pos;
	minPos.x -= PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	minPos.y -= PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	Coord3D maxPos = pos;
	maxPos.x += PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	maxPos.y += PathfindZoneManager::ZONE_BLOCK_SIZE*PATHFIND_CELL_SIZE_F;
	ICoord2D cellNdxMin, cellNdxMax;
	worldToCell(&minPos, &cellNdxMin);
	worldToCell(&maxPos, &cellNdxMax);
	Int i, j;
	for (i=cellNdxMin.x; i<=cellNdxMax.x; i++) {
		for (j=cellNdxMin.y; j<=cellNdxMax.y; j++) {
			m_zoneManager.setPassable(i, j, true);
		}
	}

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		Int i;
		for (i=0; i<3; i++)
		for( PathNode *node = path->getFirstNode(); node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = 1;
			color.green = 0.4f;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}


struct MADStruct
{
	Pathfinder					*thePathfinder;
	Object							*obj;
	ObjectID						ignoreID;
};

/*static*/ Int Pathfinder::moveAlliesDestinationCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	MADStruct* d = (MADStruct*)userData;
	if (to) {
		if (to->getPosUnit()==INVALID_ID) {
			return 0;
		}
		if (to->getPosUnit()==d->obj->getID()) {
			return 0;	// It's us.
		}
		if (to->getPosUnit()==d->ignoreID) {
			return 0;	 // It's the one we are ignoring.
		}
		Object *otherObj = TheGameLogic->findObjectByID(to->getPosUnit());
		if (otherObj==nullptr) return 0;
		if (isSameHorde(d->obj, otherObj)) return 0;
		if (d->obj->getRelationship(otherObj)!=ALLIES) {
			return 0;  // Only move allies.
		}
		if (otherObj && otherObj->getAI() && !otherObj->getAI()->isMoving() && !otherObj->getAI()->hasHeldAttack()) {
			//Kris: Patch 1.01 November 3, 2003
			//Black Lotus exploit fix -- moving while hacking.
			if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() )
			{
				return 0; // Packing or unpacking objects for example
			}
			//DEBUG_LOG(("Moving ally"));
			otherObj->getAI()->aiMoveAwayFromUnit(d->obj, CMD_FROM_AI);
		}
	}

	return 0;	// keep going
}

void Pathfinder::moveAlliesAwayFromDestination(Object *obj,const Coord3D& destination)
{
	MADStruct info;
	info.obj = obj;
	info.ignoreID = obj->getAI()->getIgnoredObstacleID();
	info.thePathfinder = this;
	PathfindLayerEnum layer = obj->getLayer();
	if (layer==LAYER_GROUND) {
		layer = TheTerrainLogic->getLayerForDestination(&destination);
	}
	iterateCellsAlongLine(*obj->getPosition(), destination, layer, moveAlliesDestinationCallback, &info);

}


struct GroundCellsStruct
{
	Pathfinder					*thePathfinder;
	Bool								centerInCell;
	Int									pathDiameter;
	PathfindCell				*goalCell;
	Bool								crusher;
};

/*static*/ Int Pathfinder::groundCellsCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	GroundCellsStruct* d = (GroundCellsStruct*)userData;
	if (from && to) {
			if (to->hasInfo()) {
				if (to->getOpen() || to->getClosed())
				{
					// already on one of the lists
					return 1; // abort.
				}
			}
			// See how wide the cell is.
			Int clearDiameter = d->thePathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->pathDiameter);
			if (clearDiameter != d->pathDiameter) {
				return 1;
			}
			ICoord2D newCellCoord;
			newCellCoord.x = to_x;
			newCellCoord.y = to_y;
			if (!to->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
 				return 1;
			}

			UnsignedInt newCostSoFar = from->getCostSoFar() + 0.5f*COST_ORTHOGONAL;
			to->setBlockedByAlly(false);

			Int costRemaining = 0;
			costRemaining = to->costToGoal( d->goalCell );
			to->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			to->setParentCell(from) ;
			to->setTotalCost(to->getCostSoFar() + costRemaining) ;

			// insert to in open list such that open list is sorted, smallest total path cost first
			to->putOnSortedOpenList( d->thePathfinder->m_openList );
	}

	return 0;	// keep going
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findGroundPath( const Coord3D *from,
													 const Coord3D *rawTo, Int pathDiameter, Bool crusher)
{
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
#ifdef INTENSE_DEBUG
	DEBUG_LOG(("Find ground path..."));
#endif
	Bool centerInCell = false;

	m_zoneManager.clearPassableFlags();
	Bool isHuman = true;

	Path *hPat = internal_findHierarchicalPath(isHuman, LOCOMOTORSURFACE_GROUND, from, rawTo, false, false);
	if (hPat) {
		deleteInstance(hPat);
	}	else {
		m_zoneManager.setAllPassable();
	}

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);

	ICoord2D cell;
	worldToCell( to, &cell );

	if (pathDiameter!=clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)) {
		Int offset=1;
		ICoord2D newCell;
		const Int MAX_OFFSET = 8;
		while (offset<MAX_OFFSET) {
			newCell = cell;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.y -= offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			cell.x += offset;
			if (clearCellForDiameter(crusher, cell.x, cell.y, destinationLayer, pathDiameter)==pathDiameter) break;
			offset++;
			cell = newCell;
		}
		if (offset >= MAX_OFFSET) {
			return nullptr;
		}
	}

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (goalCell == nullptr) {
		return nullptr;
	}
	if (!goalCell->allocateInfo(cell)) {
		return nullptr;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (parentCell == nullptr) {
		{
			goalCell->releaseInfo();
		}
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}


	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(LOCOMOTORSURFACE_GROUND, false, goalCell->getZone());

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}
	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	// TheSuperHackers @fix helmutbuhler This was originally uninitialized and in the loop below.

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Int cellCount = 0;
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" time %d msec %d cells", (::GetTickCount()-startTimeMS), cellCount));
	DEBUG_LOG((" SUCCESS"));
#endif
#if defined(RTS_DEBUG)
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS;
			if (show)
				debugShowSearch(true);
#endif
			m_isTunneling = false;
			// construct and return path
			Path *path =  buildGroundPath(crusher, from, goalCell, centerInCell, pathDiameter );
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		GroundCellsStruct info;
		info.thePathfinder = this;
		info.centerInCell = centerInCell;
		info.pathDiameter = pathDiameter;
		info.goalCell = goalCell;
		info.crusher = crusher;
		ICoord2D start, end;
		start.x = parentCell->getXIndex();
		start.y = parentCell->getYIndex();
		end.x = goalCell->getXIndex();
		end.y = goalCell->getYIndex();
		iterateCellsAlongLine(start, end, parentCell->getLayer(), groundCellsCallback, &info);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		// TheSuperHackers @fix Mauller 23/05/2025 Fixes uninitialized variable.
		UnsignedInt newCostSoFar = 0;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == nullptr)
				continue;

			if ((newCell->getLayer()==LAYER_GROUND) && !m_zoneManager.isPassable(newCellCoord.x, newCellCoord.y)) {
				// check if we are within 3.
				Bool passable = false;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y+3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x+3, newCellCoord.y-3)) passable = true;
				if (m_zoneManager.clipIsPassable(newCellCoord.x-3, newCellCoord.y-3)) passable = true;
				if (!passable) continue;
			}

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists
					onList = true;
				}
			}
			Int clearDiameter = 0;
			if (newCell!=goalCell) {

				if (i>=firstDiagonal) {
					// make sure one of the adjacent sides is open.
					if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
						continue;
					}
				}

				// See how wide the cell is.
				clearDiameter = clearCellForDiameter(crusher, newCellCoord.x, newCellCoord.y, newCell->getLayer(), pathDiameter);
				if (newCell->getType() != PathfindCell::CELL_CLEAR) {
					continue;
				}
				if (newCell->getPinched()) {
					continue;
				}
				neighborFlags[i] = true;

				if (!newCell->allocateInfo(newCellCoord)) {
					// Out of cells for pathing...
 					continue;
				}
				cellCount++;
			}
			newCostSoFar = newCell->costSoFar( parentCell );
			if (clearDiameter<pathDiameter) {
				int delta = pathDiameter-clearDiameter;
				newCostSoFar += 0.6f*(delta*COST_ORTHOGONAL);
			}
			newCell->setBlockedByAlly(false);
			Int costRemaining = 0;
			costRemaining = newCell->costToGoal( goalCell );

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}
			newCell->setCostSoFar(newCostSoFar);
			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;
			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	}
	// failure - goal cannot be reached
#ifdef INTENSE_DEBUG
	DEBUG_LOG((" FAILURE"));
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = (Int)(WWMath::SqrtOrigin((float)(dx*dx+dy*dy))/(PATHFIND_CELL_SIZE_F/2));
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}
#endif

	DEBUG_LOG(("%d FindGroundPath failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f", (::GetTickCount()-startTimeMS)/1000.0f));

#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}

static UnsignedInt memberRouteEstimate(const PathfindCell& cell, const PathfindCell& goal)
{
	Int dx = cell.getXIndex() - goal.getXIndex();
	Int dy = cell.getYIndex() - goal.getYIndex();
	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	const Int longer = dx > dy ? dx : dy;
	const Int shorter = dx > dy ? dy : dx;
	return COST_ORTHOGONAL*longer + 4*shorter;
}

static Bool joinsLayer(const PathfindCell& from, const PathfindCell& to)
{
	return to.getLayer() == from.getLayer() || to.getLayer() == from.getConnectLayer() ||
		to.getConnectLayer() == from.getLayer() ||
		(from.getConnectLayer() == LAYER_WALL && to.getConnectLayer() == LAYER_WALL);
}

Path *Pathfinder::findMemberRoute(const Object *member, const Coord3D& goal)
{
	enum { MEMBER_ROUTE_MAX_OPENED = 200, MEMBER_ROUTE_OBSTACLE_COST = 1000, MEMBER_ROUTE_PINCH_RANGE = 3 };
	if (!m_isMapReady || !member || !member->getAI())
		return nullptr;
	Int radius;
	Bool center;
	getRadiusAndCenter(member, radius, center);
	const Bool rests = restsInCellCenter(member, center);
	const auto cellOf = [this, rests](const Coord3D& position) {
		Coord3D adjusted = position;
		if (!rests) {
			adjusted.x += PATHFIND_CELL_SIZE_F/2;
			adjusted.y += PATHFIND_CELL_SIZE_F/2;
		}
		ICoord2D cell;
		worldToCell(&adjusted, &cell);
		return cell;
	};
	const ICoord2D startIndex = cellOf(*member->getPosition());
	const ICoord2D goalIndex = cellOf(goal);
	if (startIndex.x == goalIndex.x && startIndex.y == goalIndex.y)
		return nullptr;

	const LocomotorSurfaceTypeMask surfaces = routingSurfaces(member->getAI()->getLocomotorSet(), member);
	const Bool isCrusher = member->getCrusherLevel() > 0;
	m_ignoreObstacleID = INVALID_ID;
	PathfindCell *goalCell = getCell(TheTerrainLogic->getLayerForDestination(&goal), goalIndex.x, goalIndex.y);
	if (!goalCell || !validMovementPosition(isCrusher, surfaces, goalCell, nullptr, member))
		return nullptr;
	PathfindCell *startCell = getCell(member->getLayer(), startIndex.x, startIndex.y);
	if (!startCell)
		return nullptr;
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (!goalCell->allocateInfo(goalIndex))
		return nullptr;
	if (!startCell->allocateInfo(startIndex)) {
		goalCell->releaseInfo();
		return nullptr;
	}
	startCell->startPathfind(nullptr);
	startCell->setTotalCost(memberRouteEstimate(*startCell, *goalCell));
	{
		m_openList.reset();
		startCell->putOnSortedOpenList(m_openList);
	}
	m_closedList.reset();

	static const ICoord2D delta[] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
	const Int adjacent[5] = { 0, 1, 2, 3, 0 };
	Int opened = 0;
	Path *route = nullptr;
	while (!m_openList.empty()) {
		PathfindCell *parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);
		if (parentCell == goalCell) {
			route = newInstance(Path);
			prependCells(route, member->getPosition(), goalCell, rests);
			for (PathNode *node = route->getFirstNode(); node; node = node->getNext())
				node->setNextOptimized(node->getNext());
			route->markOptimized();
			break;
		}
		parentCell->putOnClosedList(m_closedList);
		if (opened > MEMBER_ROUTE_MAX_OPENED)
			break;
		checkChangeLayers(parentCell);
		Bool open[8] = { 0 };
		for (Int i = 0; i < 8; ++i) {
			const ICoord2D index = { parentCell->getXIndex() + delta[i].x, parentCell->getYIndex() + delta[i].y };
			PathfindCell *cell = getCell(parentCell->getLayer(), index.x, index.y);
			if (!cell || (cell->hasInfo() && (cell->getOpen() || cell->getClosed())) || !joinsLayer(*parentCell, *cell))
				continue;
			if (i >= 4 && !open[adjacent[i-4]] && !open[adjacent[i-3]])
				continue;
			const Bool fresh = !cell->hasInfo();
			if (fresh && !cell->allocateInfo(index))
				continue;
			if (!validMovementPosition(isCrusher, surfaces, cell, parentCell, member)) {
				cell->putOnClosedList(m_closedList);
				continue;
			}
			open[i] = true;
			if (fresh)
				++opened;
			UnsignedInt cost = cell->costSoFar(parentCell);
			const Int toGoal = abs(index.x - goalIndex.x) + abs(index.y - goalIndex.y);
			if (cell->getPinched() && toGoal > MEMBER_ROUTE_PINCH_RANGE)
				cost += COST_ORTHOGONAL;
			if (cell->getType() == PathfindCell::CELL_OBSTACLE)
				cost += MEMBER_ROUTE_OBSTACLE_COST;
			cell->setBlockedByAlly(false);
			cell->setCostSoFar(cost);
			cell->setParentCell(parentCell);
			cell->setTotalCost(cost + memberRouteEstimate(*cell, *goalCell));
			cell->putOnSortedOpenList(m_openList);
		}
	}
	cleanOpenAndClosedLists();
	goalCell->releaseInfo();
	return route;
}

/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
void Pathfinder::processHierarchicalCell( const ICoord2D &scanCell, const ICoord2D &delta, PathfindCell *parentCell,
																				 PathfindCell *goalCell, zoneStorageType parentZone,
																				 zoneStorageType *examinedZones, Int &numExZones,
																				 LocomotorSurfaceTypeMask locomotorSurface, Bool crusher, Int &cellCount)
{
	if (scanCell.x<m_extent.lo.x || scanCell.x>m_extent.hi.x ||
		scanCell.y<m_extent.lo.y || scanCell.y>m_extent.hi.y) {
		return;
	}
	if (parentZone == PathfindZoneManager::UNINITIALIZED_ZONE) {
		return;
	}
	const Bool usesDeepWater = (locomotorSurface & LOCOMOTORSURFACE_DEEP_WATER) != 0;
	const LocomotorSurfaceTypeMask surfaces = usesDeepWater ? locomotorSurface : LOCOMOTORSURFACE_GROUND;
	if (parentZone == m_zoneManager.getBlockZone(surfaces,
		crusher, scanCell.x, scanCell.y, m_map)) {
		PathfindCell *newCell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
		if (!usesDeepWater)
		{
			if (!newCell->hasInfo() || newCell->getOpen() || newCell->getClosed())
				return;
			if (parentZone != newCell->getZone())
				return;
		}

		ICoord2D adjacentCell = scanCell;
		adjacentCell.x += delta.x;
		adjacentCell.y += delta.y;
		if (adjacentCell.x<m_extent.lo.x || adjacentCell.x>m_extent.hi.x ||
			adjacentCell.y<m_extent.lo.y || adjacentCell.y>m_extent.hi.y) {
			return;
		}
		PathfindCell *adjNewCell = getCell(LAYER_GROUND, adjacentCell.x, adjacentCell.y);
		if (adjNewCell->hasInfo() && (adjNewCell->getOpen() || adjNewCell->getClosed())) return; // already looked at this one.
		const zoneStorageType newZone = m_zoneManager.getBlockZone(surfaces,
							crusher, adjacentCell.x, adjacentCell.y, m_map);
		const zoneStorageType parentGlobalZone = m_zoneManager.getEffectiveZone(surfaces,
			crusher, usesDeepWater ? newCell->getZone() : parentZone);
		const zoneStorageType newGlobalZone = m_zoneManager.getEffectiveZone(surfaces,
			crusher, usesDeepWater ? adjNewCell->getZone() : newZone);
		if (newGlobalZone != parentGlobalZone) {
			return; // can't step over. jba.
		}
		Int j;
		Bool found=false;
		for (j=0; j<numExZones; j++) {
			if (examinedZones[j] == newZone) {
				found = true;
				break;
			}
		}
		if (found) {
			return;
		}

		if (!usesDeepWater)
		{
			newCell->putOnClosedList(m_closedList);
		}

		if (adjNewCell->allocateInfo(adjacentCell))
		{

			cellCount++;
			Int curCost = adjNewCell->costToHierGoal(parentCell);
			Int remCost = adjNewCell->costToHierGoal(goalCell);
			if (adjNewCell->getPinched() || newCell->getPinched()) {
				curCost += 2*COST_ORTHOGONAL;
			}	else {
				examinedZones[numExZones] = newZone;
				numExZones++;
			}

			adjNewCell->setCostSoFar(parentCell->getCostSoFar() + curCost);
			adjNewCell->setTotalCost(adjNewCell->getCostSoFar()+remCost);
			adjNewCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			adjNewCell->putOnSortedOpenList( m_openList );
		}

	}
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, FALSE);
}


/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestHierarchicalPath( Bool isHuman, const LocomotorSet& locomotorSet, const Coord3D *from,
													 const Coord3D *to, Bool crusher)
{
	return internal_findHierarchicalPath(isHuman, locomotorSet.getValidSurfaces(), from, to, crusher, TRUE);
}



/**
 * Find a short, valid path between given locations.
 * Uses A* algorithm.
 */
Path *Pathfinder::internal_findHierarchicalPath( Bool isHuman, const LocomotorSurfaceTypeMask locomotorSurface, const Coord3D *from,
													 const Coord3D *rawTo, Bool crusher, Bool closestOK)
{
	//CRCDEBUG_LOG(("Pathfinder::findGroundPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif

	if (rawTo->x == 0.0f && rawTo->y == 0.0f) {
		DEBUG_LOG(("Attempting pathfind to 0,0, generally a bug."));
		return nullptr;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	if (m_isMapReady == false) {
		return nullptr;
	}

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	m_isTunneling = false;

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);

	ICoord2D cell;
	worldToCell( to, &cell );

	// determine goal cell
	PathfindCell *goalCell = getCell( destinationLayer, cell.x, cell.y );
	if (!goalCell) {
		return nullptr;
	}

	if (!goalCell->allocateInfo(cell)) {
		return nullptr;
	}

	// determine start cell
	ICoord2D startCellNdx;
	PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getClippedCell( layer,&clipFrom );
	if (!parentCell) {
		return nullptr;
	}

	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &startCellNdx);
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return nullptr;
		}
	}

	Int zone1, zone2;
	// m_isCrusher = false;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSurface, false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSurface, false, goalCell->getZone());

	if ( zone1 != zone2) {
		goalCell->releaseInfo();
		parentCell->releaseInfo();
		return nullptr;
	}

	parentCell->startPathfind(goalCell);

	// "closed" list is initially empty
	m_closedList.reset();

	Int cellCount = 0;

	zoneStorageType goalBlockZone;
	ICoord2D goalBlockNdx;
	if (goalCell->getLayer()==LAYER_GROUND) {
		goalBlockZone = m_zoneManager.getBlockZone(locomotorSurface,
			crusher, goalCell->getXIndex(), goalCell->getYIndex(), m_map);

		goalBlockNdx.x = goalCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		goalBlockNdx.y = goalCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
	}	else {
		goalBlockZone = goalCell->getZone();
		goalBlockNdx.x = -1;
		goalBlockNdx.y = -1;
	}

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	if (parentCell->getLayer()!=LAYER_GROUND) {
		PathfindLayerEnum layer = parentCell->getLayer();
		// We're starting on a bridge, so link to land at the bridge end points.
		ICoord2D ndx;
		ICoord2D toNdx;
		m_layers[layer].getStartCellIndex(&ndx);
		m_layers[layer].getEndCellIndex(&toNdx);
 		PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
		PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y);
		if (cell && startCell) {
			// Close parent cell;
			parentCell->removeFromOpenList(m_openList);
			parentCell->putOnClosedList(m_closedList);
			if (!startCell->allocateInfo(ndx)) {
				// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
				// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
				{
					cleanOpenAndClosedLists();
					goalCell->releaseInfo();
				}
				return nullptr;
			}
			startCell->setParentCellHierarchical(parentCell);
			cellCount++;
			Int curCost = startCell->costToHierGoal(parentCell);
			Int remCost = startCell->costToHierGoal(goalCell);
			startCell->setCostSoFar(curCost);
			startCell->setTotalCost(remCost);
			startCell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			startCell->putOnSortedOpenList( m_openList );

			cellCount++;
			if(!cell->allocateInfo(toNdx)) {
				// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
				// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
				{
					cleanOpenAndClosedLists();
					goalCell->releaseInfo();
				}
				return nullptr;
			}
			curCost = cell->costToHierGoal(parentCell);
			remCost = cell->costToHierGoal(goalCell);
			cell->setCostSoFar(curCost);
			cell->setTotalCost(remCost);
			cell->setParentCellHierarchical(parentCell);
			// insert newCell in open list such that open list is sorted, smallest total path cost first
			cell->putOnSortedOpenList( m_openList );
		}
	}

	PathfindCell *closestCell = nullptr;
	Real closestDistSqr = sqr(HUGE_DIST);
	const Bool usesDeepWater = (locomotorSurface & LOCOMOTORSURFACE_DEEP_WATER) != 0;

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		zoneStorageType parentZone;
		if (parentCell->getLayer()==LAYER_GROUND) {
			parentZone = m_zoneManager.getBlockZone(locomotorSurface,
				crusher, parentCell->getXIndex(), parentCell->getYIndex(), m_map);
		}	else {
			parentZone = parentCell->getZone();
		}

		Bool reachedGoal = false;

		Int blockX = parentCell->getXIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		Int blockY = parentCell->getYIndex()/PathfindZoneManager::ZONE_BLOCK_SIZE;
		if (parentZone == goalBlockZone) {
			if (goalBlockNdx.x == -1 || (blockX==goalBlockNdx.x && blockY == goalBlockNdx.y)) {
				reachedGoal = true;
			} else {
				DEBUG_LOG(("Hmm, got match before correct cell."));
			}
		}

		ICoord2D zoneBlockExtent;
		m_zoneManager.getExtent(zoneBlockExtent);

		if (!reachedGoal && m_zoneManager.interactsWithBridge(parentCell->getXIndex(), parentCell->getYIndex())) {
			Int i;
			for (i=0; i<=LAYER_LAST; i++) {
				if (m_layers[i].isUnused() || m_layers[i].isDestroyed()) {
					continue;
				}
				ICoord2D ndx;
				ICoord2D toNdx;
				m_layers[i].getStartCellIndex(&ndx);
				m_layers[i].getEndCellIndex(&toNdx);
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE != blockX ||
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE != blockY) {
					m_layers[i].getStartCellIndex(&toNdx);
					m_layers[i].getEndCellIndex(&ndx);
				}
				if (ndx.x<0 || ndx.y<0) continue;
				if (toNdx.x<0 || toNdx.y<0) continue;
				if (ndx.x/PathfindZoneManager::ZONE_BLOCK_SIZE == blockX &&
						ndx.y/PathfindZoneManager::ZONE_BLOCK_SIZE == blockY) {
					// Bridge connects to this block.
					Int bridgeZone = m_zoneManager.getBlockZone(locomotorSurface, crusher, ndx.x, ndx.y, m_map);
					if (bridgeZone != parentZone) {
						continue;
					}
					// We have a winner.
					if (m_layers[i].getZone() == goalBlockZone) {
						reachedGoal = true;
						break;
					}
 					PathfindCell *cell = getCell(LAYER_GROUND, toNdx.x, toNdx.y);
					if (!cell)
						continue;

					if (cell->hasInfo() && (cell->getClosed() || cell->getOpen()))
						continue;

					PathfindCell *startCell = getCell(LAYER_GROUND, ndx.x, ndx.y);
					if (!startCell)
						continue;

					if (startCell != parentCell) {
						if(!startCell->allocateInfo(ndx)) {
							// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
							// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
							{
								cleanOpenAndClosedLists();
								goalCell->releaseInfo();
							}
							return nullptr;
						}
						startCell->setParentCellHierarchical(parentCell);
						if (!startCell->getClosed() && !startCell->getOpen()) {
							startCell->putOnClosedList(m_closedList);
						}
					}
					if(!cell->allocateInfo(toNdx)) {
						// TheSuperHackers @info We need to forcefully cleanup dangling pathfinding cells if this failure condition is hit in retail
						// Retail clients will crash beyond this point, but we attempt to recover by performing a full cleanup then enabling the fixed pathfinding codepath
						{
							cleanOpenAndClosedLists();
							goalCell->releaseInfo();
						}
						return nullptr;
					}
					cell->setParentCellHierarchical(startCell);

					cellCount++;
					Int curCost = cell->costToHierGoal(startCell);
					Int remCost = cell->costToHierGoal(goalCell);

					cell->setCostSoFar(startCell->getCostSoFar() + curCost);
					cell->setTotalCost(cell->getCostSoFar()+remCost);
					cell->setParentCellHierarchical(startCell);
					// insert newCell in open list such that open list is sorted, smallest total path cost first
					cell->putOnSortedOpenList( m_openList );

				}
			}
		}

		if (reachedGoal)
		{
			if (parentCell != goalCell) {
				goalCell->setParentCellHierarchical(parentCell);
			}
			// success - found a path to the goal

			m_isTunneling = false;
			// construct and return path
			Path *path =  buildHierarchicalPath( from, goalCell );
#if defined(RTS_DEBUG)
			Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
			show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
			if (show)	{
				debugShowSearch(true);
			}
#endif
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
			}
			return path;
		}

#if defined(RTS_DEBUG)
#if 0
		Bool show = TheGlobalData->m_debugAI==AI_DEBUG_PATHS;
		show |= (TheGlobalData->m_debugAI==AI_DEBUG_GROUND_PATHS);
		if (show)	{
			extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 			RGBColor color;
			color.blue = 1;
			color.red = 1;
			color.green = 0;
			Coord3D pos;
			pos.x = ((blockX+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.y = ((blockY+0.5f)*PathfindZoneManager::ZONE_BLOCK_SIZE)*PATHFIND_CELL_SIZE_F ;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, 5*PATHFIND_CELL_SIZE_F, 300, color);
		}
#endif
#endif
		Real dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		Real dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		Real distSqr = dx*dx+dy*dy;
		if (distSqr < closestDistSqr) {
			closestCell = parentCell;
			closestDistSqr = distSqr;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		Int i;
		zoneStorageType examinedZones[PathfindZoneManager::ZONE_BLOCK_SIZE];
		Int numExZones = 0;
		// Left side.
		if (blockX>0) {
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;
				ICoord2D delta;
				delta.x = -1; // left side moves -1.
				delta.y = 0;

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if (!usesDeepWater && cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, locomotorSurface, crusher, cellCount);
			}
		}
		// Right side.
		if (blockX<zoneBlockExtent.x-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.x = blockX*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.y = (blockY*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.y += offset;
				ICoord2D delta;
				delta.x = 1; // right side moves +1.
				delta.y = 0;

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if (!usesDeepWater && cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, locomotorSurface, crusher, cellCount);
			}
		}
		// Top side.
		if (blockY>0) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;
				ICoord2D delta;
				delta.x = 0;
				delta.y = -1;	// Top side moves -1.

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if (!usesDeepWater && cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, locomotorSurface, crusher, cellCount);
			}
		}
		// Bottom side.
		if (blockY<zoneBlockExtent.y-1) {
			numExZones = 0;
			for (i=1; i<=PathfindZoneManager::ZONE_BLOCK_SIZE; i++) {
			ICoord2D scanCell;
				scanCell.y = blockY*PathfindZoneManager::ZONE_BLOCK_SIZE;
				scanCell.y += PathfindZoneManager::ZONE_BLOCK_SIZE-1;
				scanCell.x = (blockX*PathfindZoneManager::ZONE_BLOCK_SIZE);
				scanCell.x += PathfindZoneManager::ZONE_BLOCK_SIZE/2;
				Int offset = i>>1;
				if (i&1) offset = -offset;
				scanCell.x += offset;
				ICoord2D delta;
				delta.x = 0;
				delta.y = 1; // Top side moves +1.

				PathfindCell *cell = getCell(LAYER_GROUND, scanCell.x, scanCell.y);
				if (!cell)
					continue;

				if (!usesDeepWater && cell->hasInfo() && (cell->getClosed() || cell->getOpen())) {
					if (parentZone == m_zoneManager.getBlockZone(locomotorSurface, crusher, scanCell.x, scanCell.y, m_map))
						break;
				}

				if (isHuman && checkCellOutsideExtents(scanCell))
					continue;

				processHierarchicalCell(scanCell, delta, parentCell,
					goalCell, parentZone, examinedZones, numExZones, locomotorSurface, crusher, cellCount);
			}
		}
	}

	if (closestOK && closestCell) {
		m_isTunneling = false;
		// construct and return path
		Path *path =  buildHierarchicalPath( from, closestCell );

		{
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
		}
		return path;
	}

	// failure - goal cannot be reached
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		addIcon(nullptr, 0, 0, color);
		debugShowSearch(false);
		Coord3D pos;
		pos = *from;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		pos = *to;
		pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
		addIcon(&pos, 3*PATHFIND_CELL_SIZE_F, 600, color);
		Real dx, dy;
		dx = from->x - to->x;
		dy = from->y - to->y;

		Int count = (Int)(WWMath::SqrtOrigin((float)(dx*dx+dy*dy))/(PATHFIND_CELL_SIZE_F/2));
		if (count<2) count = 2;
		Int i;
		color.green = 0;
		for (i=1; i<count; i++) {
			pos.x = from->x + (to->x-from->x)*i/count;
			pos.y = from->y + (to->y-from->y)*i/count;
			pos.z = TheTerrainLogic->getGroundHeight( pos.x, pos.y ) + 0.5f;
			addIcon(&pos, PATHFIND_CELL_SIZE_F/2, 60, color);

		}
	}
#endif

	DEBUG_LOG(("%d FindHierarchicalPath failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
	DEBUG_LOG(("time %f", (::GetTickCount()-startTimeMS)/1000.0f));

#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}

	return nullptr;
}


/**
 * Does any broken bridge join from and to?
 * True means that if bridge BridgeID is repaired, there is a land path from to to..
 */
Bool Pathfinder::findBrokenBridge(const LocomotorSet& locoSet,
																	const Coord3D *from, const Coord3D *to, ObjectID *bridgeID)
{
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);

	Int zone1, zone2;
	*bridgeID = INVALID_ID;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, goalCell->getZone());
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone1 = m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone1);
	zone2 =  m_zoneManager.getEffectiveZone(locoSet.getValidSurfaces(), false, zone2);

	// If the terrain is connected using this locomotor set, we can path somehow.
	if (zone1 == zone2) {
		// There is not terrain blocking the from & to.
		return false;
	}

	// Check broken bridges.
	Int i;
	for (i=0; i<=LAYER_LAST; i++) {
		if (m_layers[i].isDestroyed()) {
			if (m_layers[i].connectsZones(&m_zoneManager, locoSet, zone1, zone2)) {
				*bridgeID = m_layers[i].getBridgeID();
				return true;
			}
		}
	}
	return false;
}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExist(const LocomotorSet& locomotorSet,
	const Coord3D* from, const Coord3D* to, const Object* obj)
{
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	if (!validMovementPosition(false, destinationLayer, locomotorSet, to)) {
		return false;
	}
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}
	const Bool canScale = locomotorSet.canScaleWalls(obj);
	Bool doingTerrainZone = canScale;
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone());

	if (parentCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
		if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
			// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
			// It is better to return a false positive than a false negative. jba.
			return true;
		}
	}
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());
	if (goalCell->getType() == PathfindCell::CELL_OBSTACLE) {
		doingTerrainZone = true;
	}
	if (doingTerrainZone) {
		zone1 = parentCell->getZone();
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1);
		zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
		zone2 = goalCell->getZone();
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
		zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2);
		zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	}
	const Bool canUseWallLayer = obj ? canScale : locomotorSet.scalesWalls();
	if (zone1 == zone2 || (canUseWallLayer && !m_layers[LAYER_WALL].isUnused() &&
		(fromLayer == LAYER_WALL || destinationLayer == LAYER_WALL))) {
		return true;
	}
	return FALSE;

}

Bool Pathfinder::canReachZoneThroughPortals(const LocomotorSet& locomotorSet,
	const Object* obj, const Coord3D* from, const Coord3D* to)
{
	if (!obj || !from || !to)
		return FALSE;

	const PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	if (!validMovementPosition(false, destinationLayer, locomotorSet, to))
		return FALSE;

	const PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	const PathfindCell* parentCell = getClippedCell(fromLayer, from);
	const PathfindCell* goalCell = getClippedCell(destinationLayer, to);
	if (!parentCell || !goalCell || goalCell->getType() == PathfindCell::CELL_CLIFF)
		return FALSE;

	const LocomotorSurfaceTypeMask validSurfaces = locomotorSet.getValidSurfaces();
	const Bool canScale = locomotorSet.canScaleWalls(obj);
	const Bool doingTerrainZone = canScale ||
		parentCell->getType() == PathfindCell::CELL_OBSTACLE ||
		goalCell->getType() == PathfindCell::CELL_OBSTACLE;

	const auto effectiveZoneForCell = [this, validSurfaces, doingTerrainZone](const PathfindCell* cell) -> Int
	{
		if (!cell)
			return PathfindZoneManager::UNINITIALIZED_ZONE;
		zoneStorageType zone = cell->getZone();
		if (doingTerrainZone || cell->getType() == PathfindCell::CELL_OBSTACLE)
		{
			zone = m_zoneManager.getEffectiveTerrainZone(zone);
			zone = m_zoneManager.getEffectiveZone(validSurfaces, FALSE, zone);
			return m_zoneManager.getEffectiveTerrainZone(zone);
		}
		return m_zoneManager.getEffectiveZone(validSurfaces, FALSE, zone);
	};

	const Int startZone = effectiveZoneForCell(parentCell);
	const Int goalZone = effectiveZoneForCell(goalCell);
	if (startZone == goalZone ||
		startZone == PathfindZoneManager::UNINITIALIZED_ZONE ||
		goalZone == PathfindZoneManager::UNINITIALIZED_ZONE)
		return FALSE;

	const auto resolveEffectiveZone = [this, &effectiveZoneForCell](const Coord3D& pos) -> Int
	{
		const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(&pos);
		return effectiveZoneForCell(getClippedCell(layer, &pos));
	};

	std::map<Int, std::vector<Int>> edges;
	const NameKeyType portalKey = NAMEKEY("DynamicPortalBehaviour");

	for (const Object* candidate = TheGameLogic->getFirstObject(); candidate; candidate = candidate->getNextObject())
	{
		if (candidate->isEffectivelyDead() || candidate->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
			continue;

		for (BehaviorModule** module = candidate->getBehaviorModules(); module && *module; ++module)
		{
			if ((*module)->getModuleNameKey() != portalKey)
				continue;
			const auto* portal = static_cast<const DynamicPortalBehaviour*>(*module);
			std::vector<DynamicPortalBehaviour::PortalTransition> transitions;
			if (!portal->collectPortalTransitions(*obj, transitions))
				continue;
			for (const auto& edge : transitions)
			{
				const Int fromZone = resolveEffectiveZone(edge.from);
				const Int toZone = resolveEffectiveZone(edge.to);
				if (fromZone == PathfindZoneManager::UNINITIALIZED_ZONE ||
					toZone == PathfindZoneManager::UNINITIALIZED_ZONE ||
					fromZone == toZone)
					continue;
				edges[fromZone].push_back(toZone);
			}
		}
	}

	if (edges.empty())
		return FALSE;

	std::queue<Int> pending;
	std::set<Int> visited;
	visited.insert(startZone);
	pending.push(startZone);

	while (!pending.empty())
	{
		const Int current = pending.front();
		pending.pop();
		const auto it = edges.find(current);
		if (it == edges.end())
			continue;
		for (Int next : it->second)
		{
			if (next == goalZone)
				return TRUE;
			if (visited.insert(next).second)
				pending.push(next);
		}
	}
	return FALSE;
}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the quick check, only looks at whether the terrain is possible or
 * impossible to path over.  Doesn't take other units into account.
 * False means it is impossible to path.
 * True means it is possible given the terrain, but there may be units in the way.
 */
Bool Pathfinder::clientSafeQuickDoesPathExistForUI(const LocomotorSet& locomotorSet,
	const Coord3D* from, const Coord3D* to, const Object* obj)
{
	// See if terrain or building is blocking the destination.
	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	Int zone1, zone2;

	PathfindCell *parentCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(destinationLayer, to);
	if (goalCell->getType()==PathfindCell::CELL_CLIFF) {
		return false; // No goals on cliffs.
	}

	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, parentCell->getZone());
	zone2 =  m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, goalCell->getZone());

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE ||
			zone2 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	/* Do the effective terrain zone.  This feedback is for the ui, so we won't take structures into account,
		because if they are visible it will be obvious, and if they are stealthed they should be invisible to the
		pathing as well. jba. */
	zone1 = parentCell->getZone();
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone1 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone1);
	zone1 = m_zoneManager.getEffectiveTerrainZone(zone1);
	zone2 = goalCell->getZone();
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);
	zone2 = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, zone2);
	zone2 = m_zoneManager.getEffectiveTerrainZone(zone2);

	if (zone1 == PathfindZoneManager::UNINITIALIZED_ZONE) {
		// We are in a building that just got placed, and zones haven't been updated yet. [8/8/2003]
		// It is better to return a false positive than a false negative. jba.
		return true;
	}
	const Bool canUseWallLayer = obj ? locomotorSet.canScaleWalls(obj) : locomotorSet.scalesWalls();
	if (zone1 == zone2 || (canUseWallLayer && !m_layers[LAYER_WALL].isUnused() &&
		(fromLayer == LAYER_WALL || destinationLayer == LAYER_WALL))) {
		return true;
	}
	return FALSE;

}

Bool Pathfinder::quickDoesPathExistToObject( const Object *obj, const Coord3D *from, const Object *target )
{
	if (!obj || !from || !target)
		return FALSE;
	const AIUpdateInterface *ai = obj->getAI();
	if (!ai)
		return FALSE;
	const LocomotorSet &locomotorSet = ai->getLocomotorSet();
	if (locomotorSet.getValidSurfaces() == 0)
		return FALSE;
	const Coord3D targetPos = *target->getPosition();
	const PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	const PathfindLayerEnum toLayer = TheTerrainLogic->getLayerForDestination(&targetPos);
	PathfindCell *fromCell = getClippedCell(fromLayer, from);
	PathfindCell *goalCell = getClippedCell(toLayer, &targetPos);
	if (goalCell->getType() != PathfindCell::CELL_OBSTACLE)
		return clientSafeQuickDoesPathExist(locomotorSet, from, &targetPos, obj);
	if (locomotorSet.canScaleWalls(obj) && !m_layers[LAYER_WALL].isUnused() &&
		(fromLayer == LAYER_WALL || toLayer == LAYER_WALL))
		return TRUE;
	const Int startZone = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, fromCell->getZone());
	if (startZone == PathfindZoneManager::UNINITIALIZED_ZONE)
		return TRUE;
	struct PerimeterProbe
	{
		Int zone;
	};
	const auto exitObstacle = [](Pathfinder*, PathfindCell*, PathfindCell* to, Int, Int, void* userData) -> Int {
		auto* probe = static_cast<PerimeterProbe*>(userData);
		if (!to)
			return 0;
		if (PathfindReachRules::shouldAcceptPerimeterCell(to->getType() == PathfindCell::CELL_OBSTACLE))
		{
			probe->zone = to->getZone();
			return 1;
		}
		return 0;
	};
	ICoord2D centerCell;
	worldToCell(&targetPos, &centerCell);
	const Int offset = 2 + static_cast<Int>(target->getGeometryInfo().getBoundingCircleRadius() / PATHFIND_CELL_SIZE);
	for (const PathfindReachRules::ProbeOffset& delta : PathfindReachRules::perimeterProbeOffsets(offset))
	{
		ICoord2D endCell = {centerCell.x + delta.dx, centerCell.y + delta.dy};
		PerimeterProbe probe{PathfindZoneManager::UNINITIALIZED_ZONE};
		if (iterateCellsAlongLine(centerCell, endCell, toLayer, exitObstacle, &probe) &&
			probe.zone != PathfindZoneManager::UNINITIALIZED_ZONE)
		{
			const Int probeZone = m_zoneManager.getEffectiveZone(locomotorSet.getValidSurfaces(), false, probe.zone);
			if (probeZone == startZone)
				return TRUE;
		}
	}
	return FALSE;
}

/**
 * Does any path exist from 'from' to 'to' given the locomotor set
 * This is the careful check, looks at whether the terrain, buindings and units are possible or
 * impossible to path over.  Takes other units into account.
 * False means it is impossible to path.
 * True means it is possible to path.
 */
Bool Pathfinder::slowDoesPathExist( Object *obj,
																const Coord3D *from,
																const Coord3D *to,
																ObjectID ignoreObject)
{
	AIUpdateInterface *ai = obj->getAI();
	if (ai==nullptr) {
		return false;
	}
	const LocomotorSet &locoSet = ai->getLocomotorSet();
	m_ignoreObstacleID = ignoreObject;
	Path *path = findPath(obj, locoSet, from, to);
	m_ignoreObstacleID = INVALID_ID;
	Bool found = (path!=nullptr);

	deleteInstance(path);
	path = nullptr;

	return found;
}

void Pathfinder::clip( Coord3D *from, Coord3D *to )
{
	ICoord2D fromCell, toCell;
	ICoord2D clipFromCell, clipToCell;
	fromCell.x = REAL_TO_INT_FLOOR(from->x/PATHFIND_CELL_SIZE);
	fromCell.y = REAL_TO_INT_FLOOR(from->y/PATHFIND_CELL_SIZE);
	toCell.x = REAL_TO_INT_FLOOR(to->x/PATHFIND_CELL_SIZE);
	toCell.y = REAL_TO_INT_FLOOR(to->y/PATHFIND_CELL_SIZE);
	if (ClipLine2D(&fromCell, &toCell, &clipFromCell, &clipToCell,&m_extent)) {
		if (fromCell.x!=clipFromCell.x || fromCell.y != clipFromCell.y) {
			from->x = clipFromCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			from->y = clipFromCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
		if (toCell.x!=clipToCell.x || toCell.y != clipToCell.y) {
			to->x = clipToCell.x*PATHFIND_CELL_SIZE_F + 0.05f;
			to->y = clipToCell.y*PATHFIND_CELL_SIZE_F + 0.05f;
		}
	}

}

struct TightenPathStruct
{
	Object *obj;
	const LocomotorSet *locomotorSet;
	PathfindLayerEnum layer;
	Int		radius;
	Bool	center;
	Bool	foundNewDest;
	Coord3D orgDestPos;
	Coord3D newDestPos;
};


/*static*/ Int Pathfinder::tightenPathCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	TightenPathStruct* d = (TightenPathStruct*)userData;
	if (from == nullptr || to==nullptr) return 0; // failure
	if (d->layer != to->getLayer()) {
		return 0; // failure
	}

	Coord3D pos = d->orgDestPos;

	if (!TheAI->pathfinder()->checkForAdjust(d->obj, *d->locomotorSet, true, to_x, to_y, to->getLayer(), d->radius, d->center, &pos, nullptr))
	{
		return 0; // failure
	}
	d->foundNewDest = true;
	d->newDestPos = pos;

	return 0; // success but continue
}

/* Returns the cost, which is in the same units as coord3d distance. */
void Pathfinder::tightenPath(Object *obj, const LocomotorSet& locomotorSet, Coord3D *from,
		const Coord3D *to)
{
	TightenPathStruct info;

	getRadiusAndCenter(obj, info.radius, info.center);
	info.layer = TheTerrainLogic->getLayerForDestination(from);
	info.obj = obj;
	info.locomotorSet = &locomotorSet;
	info.foundNewDest = false;
	info.orgDestPos = *to;
	iterateCellsAlongLine(*from, *to, info.layer, tightenPathCallback, &info);
	if (info.foundNewDest) {
		*from = info.newDestPos;
	}
}


/* Returns the cost, which is in the same units as coord3d distance. */
Int Pathfinder::checkPathCost(Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Coord3D *rawTo)
{
	//CRCDEBUG_LOG(("Pathfinder::checkPathCost()"));
	if (m_isMapReady == false) return 0;
	enum {MAX_COST = 0x7fff0000};
	if (!obj) return MAX_COST;

	Int cellCount = 0;

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	PathfindLayerEnum goalLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( goalLayer,  to );
	if (goalCell == nullptr)
		return MAX_COST;


	Bool center;
	Int radius;
	getRadiusAndCenter(obj, radius, center);

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(from, &startCellNdx);
	PathfindLayerEnum fromLayer = TheTerrainLogic->getLayerForDestination(from);
	PathfindCell *parentCell = getCell( fromLayer, from );
	if (parentCell == nullptr)
		return MAX_COST;
	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return MAX_COST;
	}

	if (parentCell!=goalCell) {
		if (!parentCell->allocateInfo(startCellNdx)) {
			goalCell->releaseInfo();
			return MAX_COST;
		}
	}

	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		parentCell->releaseInfo();
		goalCell->releaseInfo();
		return MAX_COST;
	}

	parentCell->startPathfind(goalCell);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		// put parent cell onto closed list - its evaluation is finished - Retail compatible behaviour

		if (parentCell==goalCell) {
			Int cost = parentCell->getTotalCost();
			m_isTunneling = false;
			cleanOpenAndClosedLists();
			{
				parentCell->releaseInfo();
			}
			return cost;
		}

		// put parent cell onto closed list - its evaluation is finished - Fixed behaviour
		{
			parentCell->putOnClosedList( m_closedList );
		}

		if (cellCount > MAX_CELL_COUNT) {
			continue;
		}
		// Check to see if we can change layers in this cell.
		checkChangeLayers(parentCell);

		// expand search to neighboring orthogonal cells
		static ICoord2D delta[] =
		{
			{ 1, 0 },
			{ 0, 1 },
			{ -1, 0 },
			{ 0, -1 },
			{ 1, 1 },
			{ -1, 1 },
			{ -1, -1 },
			{ 1, -1 }
		};
		const Int numNeighbors = 8;
		const Int firstDiagonal = 4;
		ICoord2D newCellCoord;
		PathfindCell *newCell;
		const Int adjacent[5] = {0, 1, 2, 3, 0};
		Bool neighborFlags[8] = { 0 };

		UnsignedInt newCostSoFar = 0;

		for( int i=0; i<numNeighbors; i++ )
		{
			neighborFlags[i] = false;
			// determine neighbor cell to try
			newCellCoord.x = parentCell->getXIndex() + delta[i].x;
			newCellCoord.y = parentCell->getYIndex() + delta[i].y;

			// get the neighboring cell
			newCell = getCell(parentCell->getLayer(), newCellCoord.x, newCellCoord.y );

			// check if cell is on the map
			if (newCell == nullptr)
				continue;

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			Bool onList = false;
			if (newCell->hasInfo()) {
				if (newCell->getOpen() || newCell->getClosed())
				{
					// already on one of the lists
					onList = true;
				}
			}
			if (i>=firstDiagonal) {
				// make sure one of the adjacent sides is open.
				if (!neighborFlags[adjacent[i-4]] && !neighborFlags[adjacent[i-3]]) {
					continue;
				}
			}

			if (!validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), newCell, parentCell )) {
				continue;
			}

			neighborFlags[i] = true;

			if (!newCell->allocateInfo(newCellCoord)) {
				// Out of cells for pathing...
				{
					cleanOpenAndClosedLists();
					parentCell->releaseInfo();
					goalCell->releaseInfo();
				}
 				return cellCount;
			}
			cellCount++;

			newCostSoFar = newCell->costSoFar( parentCell );
			newCell->setBlockedByAlly(false);

			// check if this neighbor cell is already on the open (waiting to be tried)
			// or closed (already tried) lists
			if (onList)
			{
				// already on one of the lists - if existing costSoFar is less,
				// the new cell is on a longer path, so skip it
				if (newCell->getCostSoFar() <= newCostSoFar)
					continue;
			}

			// keep track of path we're building - point back to cell we moved here from
			newCell->setParentCell(parentCell) ;

			// store cost of this path
			newCell->setCostSoFar(newCostSoFar);

			Int costRemaining = 0;
			if (goalCell) {
				costRemaining = newCell->costToGoal( goalCell );
			}

			newCell->setTotalCost(newCell->getCostSoFar() + costRemaining) ;

			// if newCell was on closed list, remove it from the list
			if (newCell->getClosed())
				newCell->removeFromClosedList( m_closedList );

			// if the newCell was already on the open list, remove it so it can be re-inserted in order
			if (newCell->getOpen())
				newCell->removeFromOpenList( m_openList );

			// insert newCell in open list such that open list is sorted, smallest total path cost first
			newCell->putOnSortedOpenList( m_openList );
		}
	}

	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return MAX_COST;
}


/**
 * Find a short, valid path between the FROM location and a location NEAR the to location.
 * Uses A* algorithm.
 */
Path *Pathfinder::findClosestPath( Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
																	Coord3D *rawTo, Bool blocked, Real pathCostMultiplier, Bool moveAllies)
{
	if (FeatureFence::enabled() && obj)
		FeatureFence::note(FeatureFence::FenceEvent::Path, obj->getID(), INVALID_ID, rawTo);
	RetailLogicBenchmark::Scope benchmarkScope(RetailLogicBenchmark::Subsystem::Pathfinding);
	//CRCDEBUG_LOG(("Pathfinder::findClosestPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	if (locomotorSet.getValidSurfaces() == 0) {
		DEBUG_CRASH(("Attempting to path immobile unit."));
		return nullptr;
	}

	if (m_isMapReady == false) return nullptr;

	m_isTunneling = false;

	if (!obj) return nullptr;

	Bool canPathThroughUnits = false;
	if (obj && obj->getAIUpdateInterface()) {
		canPathThroughUnits = obj->getAIUpdateInterface()->canPathThroughUnits();
	}
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);

	Coord3D adjustTo = *rawTo;
	Coord3D *to = &adjustTo;
	if (!restsInCellCenter(obj, centerInCell)) {
		adjustTo.x += PATHFIND_CELL_SIZE_F/2;
		adjustTo.y += PATHFIND_CELL_SIZE_F/2;
	}
	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;


	Coord3D clipFrom = *from;
	clip(&clipFrom, &adjustTo);

	PathfindLayerEnum destinationLayer = TheTerrainLogic->getLayerForDestination(to);
	// determine goal cell
	PathfindCell *goalCell = getClippedCell( destinationLayer,  to );
	if (goalCell == nullptr)
		return nullptr;

	if (!locomotorSet.canScaleWalls(obj) && goalCell->getZone() == 0 && destinationLayer == LAYER_WALL) {
		return nullptr;
	}

	Bool goalOnObstacle = false;
	if (m_ignoreObstacleID != INVALID_ID) {
		// Check for object on structure.
		// srj sez: check for obstacle on AIRFIELD... only want to do this for things
		// that are "parked" on the airfield, but not for things hovering over an obstacle
		// (eg, a chinook over a supply dock).
		Object *goalObj = TheGameLogic->findObjectByID(m_ignoreObstacleID);
		if (goalObj) {
			PathfindCell *ignoreCell = getClippedCell(goalObj->getLayer(), goalObj->getPosition());
			if ( (goalCell->getObstacleID()==ignoreCell->getObstacleID()) && (goalCell->getObstacleID() != INVALID_ID) ) {
				Object* newObstacle = TheGameLogic->findObjectByID(goalCell->getObstacleID());
				if (newObstacle != nullptr && newObstacle->isKindOf(KINDOF_FS_AIRFIELD))
				{
					m_ignoreObstacleID = goalCell->getObstacleID();
					goalOnObstacle = true;
				}
				else
				{
					if (m_ignoreObstacleID == goalCell->getObstacleID()) {
						goalOnObstacle = true;
					}
				}
			}
		}
	}

	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(from, &startCellNdx);
 	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &clipFrom );
	if (parentCell == nullptr)
		return nullptr;

	const LocomotorSurfaceTypeMask surfaces = routingSurfaces(locomotorSet, obj);
	if (!validMovementPosition(isCrusher, surfaces, parentCell, nullptr, obj)) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}
	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = blocked;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	Bool gotHierarchicalPath = false;
	if (m_isTunneling || locomotorSet.canScaleWalls(obj)) {
		m_zoneManager.setAllPassable();
	}	else {
		m_zoneManager.clearPassableFlags();
		Path *hPat = findClosestHierarchicalPath(isHuman, locomotorSet, from, rawTo, false);
		if (hPat) {
			deleteInstance(hPat);
			gotHierarchicalPath = true;
		}	else {
			m_zoneManager.setAllPassable();
		}
	}
	const Bool startedStuck = m_isTunneling;

	ICoord2D pos2d;
	worldToCell(to, &pos2d);
	if (!goalCell->allocateInfo(pos2d)) {
		return nullptr;
	}
	if (parentCell!=goalCell) {
		worldToCell(&clipFrom, &pos2d);
		if (!parentCell->allocateInfo(pos2d)) {
			{
				goalCell->releaseInfo();
			}
			return nullptr;
		}
	}
	parentCell->startPathfind(goalCell);

	PathfindCell *closesetCell = nullptr;
	Real closestDistanceSqr = FLT_MAX;
	Real closestDistScreenSqr = FLT_MAX;

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();
	Int count = 0;
	UnsignedInt64 remainingGoalProbes = static_cast<UnsignedInt64>(TheGlobalData->m_maxCellsToExamineTowardsGoal) + 1;
	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//
	Bool foundGoal = false;
	while( !m_openList.empty() )
	{
		Real dx;
		Real dy;
		Real distSqr;
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		if (parentCell == goalCell)
		{
			// success - found a path to the goal
			if (!goalOnObstacle) {
				// See if the goal is a valid destination.  If not, accept closest cell.
				if (closesetCell!=nullptr && !canPathThroughUnits && !checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
					foundGoal = true;
					// Continue processing the open list to find a possibly closer cell. jba. [8/25/2003]
					continue;
				}
			}

			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>1000) {
				show = true;
				DEBUG_LOG(("FCP - cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big path FCP", false);
			}
#endif
			if (show)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path* path = buildActualPath(obj, surfaces, from, goalCell, centerInCell, blocked);
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				goalCell->releaseInfo();
			}

			return path;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );
		if (!m_isTunneling && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
			if (!startedStuck || validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell )) {
				dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
				dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
				distSqr = dx*dx+dy*dy;
				if (distSqr<closestDistScreenSqr) {
					closestDistScreenSqr = distSqr;
				}
				distSqr += (parentCell->getCostSoFar()*(parentCell->getCostSoFar()*COST_TO_DISTANCE_FACTOR_SQR))*pathCostMultiplier;
				if (distSqr < closestDistanceSqr) {
					closesetCell = parentCell;
					closestDistanceSqr = distSqr;
				}
			}
		}

		dx = IABS(goalCell->getXIndex()-parentCell->getXIndex());
		dy = IABS(goalCell->getYIndex()-parentCell->getYIndex());
		distSqr = dx*dx+dy*dy;
		// If we are 2x farther than the closest location already found, don't continue.
		if (distSqr > closestDistScreenSqr*4) {
			Bool skip = false;
			if (!gotHierarchicalPath) {
				skip = true;
			}
			if (count>2000) {
				skip = true;
			}
			if (closestDistScreenSqr < 10*10*PATHFIND_CELL_SIZE_F) {
				skip = true;
			}
			if (skip) {
				continue;
			}
		}
		// If we haven't already found the goal cell, continue examining. [8/25/2003]
		if (!foundGoal) {
			checkChangeLayers(parentCell);
			checkScaleWallTransitions(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, obj);
			count += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK, &remainingGoalProbes);
		}
	}

	if (closesetCell) {
		// success - found a path to near the goal

		Bool show = TheGlobalData->m_debugAI;

#ifdef INTENSE_DEBUG
		if (count>5000) {
			show = true;
			DEBUG_LOG(("FCP CC cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
			if( obj->getAIUpdateInterface() )
			{
				DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
			}
#endif

			DEBUG_LOG(("%d Pathfind(findClosestPath) chugged from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y));
			DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#ifdef INTENSE_DEBUG
			TheScriptEngine->AppendDebugMessage("Big path FCP CC", false);
#endif
		}
#endif
		if (show)
			debugShowSearch(true);

		m_isTunneling = false;
		rawTo->x = closesetCell->getXIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		rawTo->y = closesetCell->getYIndex()*PATHFIND_CELL_SIZE_F + PATHFIND_CELL_SIZE_F/2.0f;
		// construct and return path
		Path* path = buildActualPath(obj, surfaces, from, closesetCell, centerInCell, blocked);
		{
			cleanOpenAndClosedLists();
			parentCell->releaseInfo();
			goalCell->releaseInfo();
		}
		return path;
	}

	// failure - goal cannot be reached
#ifdef DEBUG_LOGGING
	Bool valid;
	valid = validMovementPosition( isCrusher, obj->getLayer(), locomotorSet, to ) ;

	DEBUG_LOG(("Pathfind(findClosestPath) failed from (%f,%f) to (%f,%f), original valid %d --", TheGameLogic->getFrame(), from->x, from->y, to->x, to->y, valid));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI)
		debugShowSearch(false);
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}


void Pathfinder::adjustCoordToCell(Int cellX, Int cellY, Bool centerInCell, Coord3D &pos, PathfindLayerEnum layer)
{
	if (centerInCell) {
		pos.x = ((Real)cellX + 0.5f) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY + 0.5f) * PATHFIND_CELL_SIZE_F;
	} else {
		pos.x = ((Real)cellX+0.05) * PATHFIND_CELL_SIZE_F;
		pos.y = ((Real)cellY+0.05) * PATHFIND_CELL_SIZE_F;
	}
	pos.z = TheTerrainLogic->getLayerHeight( pos.x, pos.y, layer );
}


/**
 * Work backwards from goal cell to construct final path.
 */
Path *Pathfinder::buildActualPath( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center, Bool blocked, const Coord3D* contactTravel)
{
	DEBUG_ASSERTCRASH( goalCell, ("Pathfinder::buildActualPath: goalCell == nullptr") );

	Path *path = newInstance(Path);

	if (goalCell->getPinched() && goalCell->getParentCell() && !goalCell->getParentCell()->getPinched()) {
		goalCell = goalCell->getParentCell();
	}

	prependCells(path, fromPos, goalCell, restsInCellCenter(obj, center));

	// cleanup the path by checking line of sight
	path->optimize(obj, acceptableSurfaces, blocked, contactTravel);

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS)
	{
		extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
 		RGBColor color;
		color.blue = 0;
		color.red = color.green = 1;
		Coord3D pos;
		PathNode *node = path->getFirstNode();
		for( ; node; node = node->getNext() )
		{

			// create objects to show path - they decay

			pos = *node->getPosition();
			color.red = color.green = 1;
			if (node->getLayer() != LAYER_GROUND) {
				color.red = 0;
			}
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.25f, 200, color);
		}

		// show optimized path
		for( node = path->getFirstNode(); node; node = node->getNextOptimized() )
		{
			pos = *node->getPosition();
			addIcon(&pos, PATHFIND_CELL_SIZE_F*.8f, 200, color);
		}
		setDebugPath(path);
	}
#endif
	return path;
}

/**
 * Work backwards from goal cell to construct final path.
 */
void Pathfinder::prependCells( Path *path, const Coord3D *fromPos,
																	PathfindCell *goalCell, Bool center )
{
	// traverse path cells in REVERSE order, creating path in desired order
	// skip the LAST node, as that will be in the same cell as the unit itself - so use the unit's position
	Coord3D pos;
	PathfindCell *cell, *prevCell = nullptr;
	Bool goalCellNull = (goalCell->getParentCell()==nullptr);
	PathfindCycleGuard cycleGuard(PathfindCellInfo::capacity());
	for( cell = goalCell; cell->getParentCell(); cell = cell->getParentCell() )
	{
		if (!cycleGuard.step()) {
			static bool warned = false;
			if (!warned) {
				warned = true;
				std::fprintf(stderr, "PATHFIND_PARENT_CYCLE site=prependCells limit=%u\n", PathfindCellInfo::capacity());
				std::fflush(stderr);
			}
			break;
		}
		m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
		if (prevCell && cell->getXIndex()==prevCell->getXIndex() && cell->getYIndex()==prevCell->getYIndex()) {
			// transitioning layers.
			PathfindLayerEnum layer = cell->getLayer();
			if (layer==LAYER_GROUND) {
				layer = prevCell->getLayer();
			}
			DEBUG_ASSERTCRASH(layer!=LAYER_GROUND, ("Should have at 1 non-ground layer. jba"));
			Bridge* transitionBridge = TheTerrainLogic->findBridgeLayerAt(&pos, cell->getLayer(), FALSE);
			if (!transitionBridge)
				transitionBridge = TheTerrainLogic->findBridgeLayerAt(&pos, prevCell->getLayer(), FALSE);
			if (path->getFirstNode()->getLayer() != layer && transitionBridge && transitionBridge->getAuthoredRampIndex() >= 0)
			{
				Coord3D nodePosition = *path->getFirstNode()->getPosition();
				nodePosition.z = TheTerrainLogic->getLayerHeight(nodePosition.x, nodePosition.y, layer);
				path->getFirstNode()->setPosition(&nodePosition);
			}
			path->getFirstNode()->setLayer(layer);
			continue;
		}

		Bool canOptimize = true;
		if (prevCell && cell->getLayer() != prevCell->getLayer())
		{
			if (path->getFirstNode())
				path->getFirstNode()->setCanOptimize(false);
			canOptimize = false;
		}
		if (cell->getType() == PathfindCell::CELL_CLIFF) {
			if (prevCell && prevCell->getType() != PathfindCell::CELL_CLIFF) {
				if (path->getFirstNode()) {
					path->getFirstNode()->setCanOptimize(false);
				}
			}
		}	else {
			if (prevCell && prevCell->getType() == PathfindCell::CELL_CLIFF) {
				canOptimize = false;
			}
		}

		path->prependNode( &pos, cell->getLayer() );
		path->getFirstNode()->setCanOptimize(canOptimize);
		if (cell->isBlockedByAlly()) {
			path->setBlockedByAlly(true);
		}
		if (prevCell) {
			prevCell->clearParentCell();
		}
		prevCell = cell;
	}

	m_zoneManager.setPassable(cell->getXIndex(), cell->getYIndex(), true);
	if (goalCellNull) {
		// Very short path.
		adjustCoordToCell(cell->getXIndex(), cell->getYIndex(), center, pos, cell->getLayer());
		path->prependNode( &pos, cell->getLayer() );
	}
	// put actual start position as first node on the path, so it begins right at the unit's feet
	if (fromPos->x != path->getFirstNode()->getPosition()->x || fromPos->y != path->getFirstNode()->getPosition()->y) {
		path->prependNode( fromPos, cell->getLayer() );
	}

}

void Pathfinder::setDebugPath(Path *newDebugpath)
{
	if (TheGlobalData->m_debugAI)
	{
		// copy the path for debugging
		deleteInstance(debugPath);
		debugPath = newInstance(Path);

		for( PathNode *copyNode = newDebugpath->getFirstNode(); copyNode; copyNode = copyNode->getNextOptimized() )
			debugPath->appendNode( copyNode->getPosition(), copyNode->getLayer() );
	}

}

/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const Coord3D& startWorld, const Coord3D& endWorld,
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	ICoord2D start, end;
	worldToCell( &startWorld, &start );
	worldToCell( &endWorld, &end );
	return iterateCellsAlongLine(start, end, layer, proc, userData);
}
/**
 * Given two world-space points, call callback for each cell.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Int Pathfinder::iterateCellsAlongLine( const ICoord2D &start, const ICoord2D &end,
																			PathfindLayerEnum layer, CellAlongLineProc proc, void* userData )
{
	Int delta_x = abs(end.x - start.x);			// The difference between the x's
	Int delta_y = abs(end.y - start.y);			// The difference between the y's
	Int x = start.x;												// Start x off at the first pixel
	Int y = start.y;												// Start y off at the first pixel

	Int xinc1, xinc2;
	if (end.x >= start.x)								// The x-values are increasing
	{
		xinc1 = 1;
		xinc2 = 1;
	}
	else																// The x-values are decreasing
	{
		xinc1 = -1;
		xinc2 = -1;
	}

	Int yinc1, yinc2;
	if (end.y >= start.y)               // The y-values are increasing
	{
		yinc1 = 1;
		yinc2 = 1;
	}
	else																// The y-values are decreasing
	{
		yinc1 = -1;
		yinc2 = -1;
	}

	Bool checkY = true;
	Int den, num, numadd, numpixels;
	if (delta_x >= delta_y)							// There is at least one x-value for every y-value
	{
		xinc1 = 0;												// Don't change the x when numerator >= denominator
		yinc2 = 0;												// Don't change the y for every iteration
		den = delta_x;
		num = delta_x / 2;
		numadd = delta_y;
		numpixels = delta_x;							// There are more x-values than y-values
	}
	else																// There is at least one y-value for every x-value
	{
		checkY = false;
		xinc2 = 0;												// Don't change the x for every iteration
		yinc1 = 0;												// Don't change the y when numerator >= denominator
		den = delta_y;
		num = delta_y / 2;
		numadd = delta_x;
		numpixels = delta_y;							// There are more y-values than x-values
	}

	PathfindCell* from = nullptr;
	for (Int curpixel = 0; curpixel <= numpixels; curpixel++)
	{
		PathfindCell* to = getCell( layer, x, y );
		if (to==nullptr) return 0;

		Int ret = (*proc)(this, from, to, x, y, userData);
		if (ret != 0)
			return ret;

		num += numadd;										// Increase the numerator by the top of the fraction
		if (den != 0 && num >= den)
		{
			num -= den;											// Calculate the new numerator value
			x += xinc1;											// Change the x as appropriate
			y += yinc1;											// Change the y as appropriate
			from = to;
			to = getCell( layer, x, y );
			if (to==nullptr) return 0;
			Int ret = (*proc)(this, from, to, x, y, userData);
			if (ret != 0)
				return ret;
		}
		x += xinc2;												// Change the x as appropriate
		y += yinc2;												// Change the y as appropriate

		from = to;
	}

	return 0;
}

//-----------------------------------------------------------------------------

static ObjectID getSlaverID(const Object* o)
{
	for (BehaviorModule** update = o->getBehaviorModules(); *update; ++update)
	{
		SlavedUpdateInterface* sdu = (*update)->getSlavedUpdateInterface();
		if (sdu != nullptr)
		{
			return sdu->getSlaverID();
		}
	}

	return INVALID_ID;
}

static ObjectID getContainerID(const Object* o)
{
	const Object* container = o ? o->getContainedBy() : nullptr;
	return container ? container->getID() : INVALID_ID;
}

struct segmentIntersectsStruct
{
	Object *theTallBuilding;
	ObjectID ignoreBuilding;
};

/*static*/ Int Pathfinder::segmentIntersectsBuildingCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	segmentIntersectsStruct* d = (segmentIntersectsStruct*)userData;

	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		Object *obj = TheGameLogic->findObjectByID(to->getObstacleID());
		if (obj && obj->isKindOf(KINDOF_AIRCRAFT_PATH_AROUND)) {
			if (obj->getID() == d->ignoreBuilding) {
				return 0;
			}
			d->theTallBuilding = obj;
			return 1;
		}
	}

	return 0;	// keep going
}



struct ViewBlockedStruct
{
	const Object *obj;
	const Object *objOther;
};


/*static*/ Int Pathfinder::lineBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const ViewBlockedStruct* d = (const ViewBlockedStruct*)userData;

	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{

		// we never block our own view!
		if (to->isSoleObstacle(d->obj->getID()))
			return 0;

		// nor does the object we're trying to see!
		if (to->isSoleObstacle(d->objOther->getID()))
			return 0;

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isSoleObstacle(getContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isSoleObstacle(getSlaverID(d->obj)))
			return 0;

		// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.
		if (to->isSoleObstacle(getSlaverID(d->objOther)))
			return 0;

		// if the obstacle is transparent, ignore it, since this callback is only used for line-of-sight. (srj)
		if (to->isObstacleTransparent())
			return 0;

		return 1;	// bail early
	}

	return 0;	// keep going
}

struct ViewAttackBlockedStruct
{
	const Object *obj;
	const Object *victim;
	const PathfindCell *victimCell;
	Int		skipCount;
};

/*static*/ Int Pathfinder::attackBlockedByObstacleCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	ViewAttackBlockedStruct* d = (ViewAttackBlockedStruct*)userData;

	if (d->skipCount>0) {
		d->skipCount--;
		return 0;
	}
	if (to != nullptr && (to->getType() == PathfindCell::CELL_OBSTACLE))
	{
		// we never block our own view!
		if (to->isSoleObstacle(d->obj->getID()))
			return 0;

		if (d->victim) {
			// nor does the object we're trying to attack!
			if (to->isSoleObstacle(d->victim->getID()))
				return 0;
			// if the obstacle is the item to which objOther is slaved, ignore it as an obstacle.
			if (to->isSoleObstacle(getSlaverID(d->victim)))
				return 0;
		}

		// if the obstacle is our container, ignore it as an obstacle.
		if (to->isSoleObstacle(getContainerID(d->obj)))
			return 0;

		// @todo: if the obstacle is objOther's container, AND it's a "visible" container, ignore it.

		// if the obstacle is the item to which we are slaved, ignore it as an obstacle.
		if (to->isSoleObstacle(getSlaverID(d->obj)))
			return 0;

		if (to->isObstacleTransparent())
			return 0;
		//Kris: Added the check for victimCell because in China01 -- after the intro, NW of your
		//base is a cream colored building that lies in a negative coord. When you order units to
		//force attack it, it crashes.
		if( d->victimCell && to->isSoleObstacle( d->victimCell->getObstacleID() ) )
		{
			// Victim is inside the bounds of another object.  We don't let this block us,
			// as usually it is on the edge and it looks like we should be able to shoot it. jba.
			return 0;
		}
		return 1;	// bail early
	}

	return 0;	// keep going
}

//-----------------------------------------------------------------------------
Bool Pathfinder::isViewBlockedByObstacle(const Object* obj, const Object* objOther)
{
	ViewBlockedStruct info;
	info.obj = obj;
	info.objOther = objOther;
	if (objOther && objOther->isSignificantlyAboveTerrain()) {
		return false; // We don't check los to flying objects.  jba.
	}
#if 1
	return isAttackViewBlockedByObstacle(obj, *obj->getPosition(), objOther, *objOther->getPosition());
#else
	PathfindLayerEnum layer = objOther->getLayer();
	if (layer==LAYER_GROUND) {
		layer = obj->getLayer();
	}
	Int ret = iterateCellsAlongLine(*obj->getPosition(), *objOther->getPosition(),
		layer, lineBlockedByObstacleCallback, &info);
	return ret != 0;
#endif
}


//-----------------------------------------------------------------------------
Bool Pathfinder::isAttackViewBlockedByObstacle(const Object* attacker, const Coord3D& attackerPos, const Object* victim, const Coord3D& victimPos)
{
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - attackerPos is (%g,%g,%g) (%X,%X,%X)",
	//	attackerPos.x, attackerPos.y, attackerPos.z,
	//	AS_INT(attackerPos.x),AS_INT(attackerPos.y),AS_INT(attackerPos.z)));
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() - victimPos is (%g,%g,%g) (%X,%X,%X)",
	//	victimPos.x, victimPos.y, victimPos.z,
	//	AS_INT(victimPos.x),AS_INT(victimPos.y),AS_INT(victimPos.z)));
	// Global switch to turn this off in case it doesn't work.
	if (!TheAI->getAiData()->m_attackUsesLineOfSight)
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 1"));
		return false;
	}

	// If the attacker doesn't need line of sight, isn't blocked.
	if (!attacker->isKindOf(KINDOF_ATTACK_NEEDS_LINE_OF_SIGHT))
	{
		//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 2"));
		return false;
	}

// srj sez: this is a good start at taking terrain into account for attacks, but findAttackPath needs to be smartened also
#define LOS_TERRAIN
#ifdef LOS_TERRAIN
	const Weapon* w = attacker->getCurrentWeapon();
	if (attacker->isKindOf(KINDOF_IMMOBILE)) {
		// Don't take terrain blockage into account, since we can't move around it. jba.
		w = nullptr;
	}
	if (w)
	{
		// TheSuperHackers @bugfix Stubbjax 23/08/2026 Don't consider the attack blocked if it is a contact weapon.
		// This allows weapons such as suicide bombs to be triggered if the unit is blocked by building geometry.
		if (w->isContactWeapon())
			return false;

		Bool viewBlocked;
		if (victim)
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, victim);
		else
			viewBlocked = !w->isClearGoalFiringLineOfSightTerrain(attacker, attackerPos, victimPos);

		if (viewBlocked)
		{
			//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 3"));
			return true;
		}
	}
#endif

	ViewAttackBlockedStruct info;
	info.obj = attacker;
	info.victim = victim;
	PathfindLayerEnum layer = LAYER_GROUND;
	if (victim) {
		layer = victim->getLayer();
	}
	info.victimCell = getCell(layer, &victimPos);

	info.skipCount = 0;
	if (attacker->getLayer() != LAYER_GROUND)
	{
		info.skipCount = 3;	/// srj -- someone wanna tell me what this magic number means?
												/// jba - Yes, it means that if someone is on a bridge, or rooftop, they can see
												///      3 pathfind cells out of whatever they are standing on.
												/// srj -- awesome! thank you very much :-)
		if (layer==LAYER_GROUND) {
			layer = attacker->getLayer();
		}
	}

	Int ret = iterateCellsAlongLine(attackerPos, victimPos, layer, attackBlockedByObstacleCallback, &info);
	//CRCDEBUG_LOG(("Pathfinder::isAttackViewBlockedByObstacle() 4"));
	return ret != 0;
}

static void computeNormalRadialOffset(const Coord3D& from,	Coord3D& insert, const Coord3D& to,
																			Object *obj, Real radius)
{
	Real crossProduct;
	Real dx = to.x - from.x;
	Real dy = to.y -from.y;
	Coord3D objPos = *obj->getPosition();


	Real objDx = objPos.x - from.x;
	Real objDy = objPos.y - from.y;

	crossProduct = dx*objDy - dy*objDx;

	Coord3D fromToNormal;
	fromToNormal.z = 0;
	if (crossProduct>0) {
		fromToNormal.x = dy;
		fromToNormal.y = -dx;
	}	else {
		fromToNormal.x = -dy;
		fromToNormal.y = dx;
	}
	fromToNormal.normalize();
	Real length = radius;
	insert = *obj->getPosition();
	insert.x += fromToNormal.x*length;
	insert.y += fromToNormal.y*length;

}

//-----------------------------------------------------------------------------
Bool Pathfinder::segmentIntersectsTallBuilding(const PathNode *curNode,
										PathNode *nextNode,  ObjectID ignoreBuilding, Coord3D *insertPos1,  Coord3D *insertPos2,  Coord3D *insertPos3 )
{
	segmentIntersectsStruct info;
	info.theTallBuilding = nullptr;
	info.ignoreBuilding = ignoreBuilding;

	Coord3D fromPos = *curNode->getPosition();
	Coord3D toPos = *nextNode->getPosition();

	Int i;
	for (i=0; i<2; i++) {
		Int ret = iterateCellsAlongLine(fromPos, toPos, LAYER_GROUND, segmentIntersectsBuildingCallback, &info);
		if (ret!=0 && info.theTallBuilding) {
			// see if toPos is inside the radius of the tall building.
			Coord3D bldgPos = *info.theTallBuilding->getPosition();
			Coord2D delta;
			Real radius = info.theTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
			delta.x = toPos.x - bldgPos.x;
			delta.y = toPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				toPos.x = bldgPos.x+delta.x;
				toPos.y = bldgPos.y+delta.y;
				nextNode->setPosition(&toPos);
				continue;
			}
			delta.x = fromPos.x - bldgPos.x;
			delta.y = fromPos.y - bldgPos.y;
			if (delta.length() <= radius*0.98) {
				if (delta.length() < 0.1) {
					delta.x = 1;
				}
				delta.normalize();
				delta.x *= radius;
				delta.y *= radius;
				fromPos.x = bldgPos.x+delta.x;
				fromPos.y = bldgPos.y+delta.y;
			}


			computeNormalRadialOffset(fromPos, *insertPos2, toPos, info.theTallBuilding, radius);
			computeNormalRadialOffset(fromPos, *insertPos1, *insertPos2, info.theTallBuilding, radius);
			computeNormalRadialOffset(*insertPos2, *insertPos3, toPos, info.theTallBuilding, radius);

			return true;
		}
	}

	return false;
}

//-----------------------------------------------------------------------------
Bool Pathfinder::circleClipsTallBuilding(	const Coord3D *from, const Coord3D *to, Real circleRadius, ObjectID ignoreBuilding, Coord3D *adjustTo)
{
	PartitionFilterAcceptByKindOf filterKindof(MAKE_KINDOF_MASK(KINDOF_AIRCRAFT_PATH_AROUND), KINDOFMASK_NONE);
	PartitionFilter *filters[] = {
		&filterKindof,
		nullptr
	};
	Object* tallBuilding = ThePartitionManager->getClosestObject(to, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
	if (tallBuilding) {
		Real radius = tallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
		computeNormalRadialOffset(*from, *adjustTo, *to, tallBuilding, circleRadius+radius);
		Object* otherTallBuilding = ThePartitionManager->getClosestObject(adjustTo, circleRadius, FROM_BOUNDINGSPHERE_2D, filters);
		if (otherTallBuilding && otherTallBuilding!=tallBuilding) {
			radius = otherTallBuilding->getGeometryInfo().getBoundingCircleRadius() + 2*PATHFIND_CELL_SIZE_F;
			Coord3D tmpTo = *adjustTo;
			computeNormalRadialOffset(*from, *adjustTo, tmpTo, otherTallBuilding, circleRadius+radius);
		}
		return true;
	}
	return false;
}

//-----------------------------------------------------------------------------

struct LinePassableStruct
{
	const Object *obj;
	PathfindLayerEnum layer;
	LocomotorSurfaceTypeMask acceptableSurfaces;
	Int radius;
	Bool centerInCell;
	Bool blocked;
	Bool allowPinched;
	const std::set<ObjectID>* departingGroup;
	const Object* soleContact = nullptr;
	ICoord2D previousCell = {};
	Bool passesBuildingFringes = FALSE;
};

/*static*/ Int Pathfinder::linePassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	LinePassableStruct* d = (LinePassableStruct*)userData;
	if (crossesWallHeightBand(from, to) || (d->layer == LAYER_WALL && to->getLayer() != LAYER_WALL))
		return 1;

	Bool isCrusher = d->obj ? d->obj->getCrusherLevel() > 0 : false;
	TCheckMovementInfo info;
	info.cell.x = to_x;
	info.cell.y = to_y;
	info.layer = to->getLayer();
	info.centerInCell = d->centerInCell;
	info.radius = d->radius;
	info.considerTransient = d->blocked;
	info.acceptableSurfaces = d->acceptableSurfaces;
	info.departingGroup = d->departingGroup;
	info.soleContact = d->soleContact;
	const ICoord2D previousCell = d->previousCell;
	if (from)
		info.previousCell = &previousCell;
	d->previousCell = info.cell;
	if (!pathfinder->checkForMovement(d->obj, info))
	{
		return 1;	// bail out
	}

	if (info.allyFixedCount || info.enemyFixed)
	{
		return 1;	// bail out
	}

	if (!d->allowPinched && (d->passesBuildingFringes ? pathfinder->isClosedToDeparture(to_x, to_y) : to->getPinched())) {
		return 1; // bail out.
	}

	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		if (to->getType() == PathfindCell::CELL_CLEAR) {
			return 0;
		}
	}

	if (pathfinder->validMovementPosition( isCrusher, d->acceptableSurfaces, to, from, d->obj ) == false)
	{
		return 1;	// bail out
	}

	return 0;	// keep going
}

//-----------------------------------------------------------------------------

struct GroundPathPassableStruct
{
	Int		diameter;
	Bool	crusher;
};

/*static*/ Int Pathfinder::groundPathPassableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	const GroundPathPassableStruct* d = (const GroundPathPassableStruct*)userData;
	if (crossesWallHeightBand(from, to))
		return 1;

	Int curDiameter = pathfinder->clearCellForDiameter(d->crusher, to_x, to_y, to->getLayer(), d->diameter);
	if (curDiameter==d->diameter) return 0;	//  good to go.
	if (from && to->getLayer() != LAYER_GROUND && from->getLayer() == to->getLayer()) {
		return 0;
	}

	return 1;	// failed.
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isLinePassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
																PathfindLayerEnum layer, const Coord3D& startWorld,
																const Coord3D& endWorld, Bool blocked,
																Bool allowPinched, const std::set<ObjectID>* departingGroup, const Object* soleContact)
{
	LinePassableStruct info;
	//CRCDEBUG_LOG(("Pathfinder::isLinePassable(): %d %d %d ", m_ignoreObstacleID, m_isMapReady, m_isTunneling));

	info.obj = obj;
	info.layer = layer;
	info.acceptableSurfaces = acceptableSurfaces;
	getRadiusAndCenter(obj, info.radius, info.centerInCell);
	info.blocked = blocked;
	info.allowPinched = allowPinched;
	info.departingGroup = departingGroup;
	info.soleContact = soleContact;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, layer, linePassableCallback, (void*)&info);
	return ret == 0;
}

Bool Pathfinder::isMovementSegmentPassable( const Object *obj, LocomotorSurfaceTypeMask acceptableSurfaces,
	PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld, Bool terrainOnly )
{
	ICoord2D current, end;
	if (worldToCell(&startWorld, &current) || worldToCell(&endWorld, &end))
		return false;

	const Bool isCrusher = obj->getCrusherLevel() > 0;
	const Int stepX = endWorld.x >= startWorld.x ? 1 : -1;
	const Int stepY = endWorld.y >= startWorld.y ? 1 : -1;
	const double lengthX = (static_cast<double>(endWorld.x) - startWorld.x) * stepX;
	const double lengthY = (static_cast<double>(endWorld.y) - startWorld.y) * stepY;
	PathfindCell* from = nullptr;
	for (;;)
	{
		PathfindCell* to = getCell(layer, current.x, current.y);
		if (!validMovementTerrainCell(to, acceptableSurfaces) || crossesWallHeightBand(from, to) ||
			(layer == LAYER_WALL && to->getLayer() != LAYER_WALL) || isBlockedForHuman(*to, obj))
			return false;
		if (!terrainOnly && !validMovementPosition(isCrusher, acceptableSurfaces, to, from, obj))
			return false;
		if (current.x == end.x && current.y == end.y)
			return true;
		from = to;

		const double boundaryX = (current.x + (stepX > 0)) * static_cast<double>(PATHFIND_CELL_SIZE);
		const double boundaryY = (current.y + (stepY > 0)) * static_cast<double>(PATHFIND_CELL_SIZE);
		const double crossX = (boundaryX - startWorld.x) * stepX * lengthY;
		const double crossY = (boundaryY - startWorld.y) * stepY * lengthX;
		const Bool advanceX = current.x != end.x && (current.y == end.y || crossX <= crossY);
		const Bool advanceY = current.y != end.y && (current.x == end.x || crossY <= crossX);
		if (advanceX)
			current.x += stepX;
		if (advanceY)
			current.y += stepY;
	}
}

Bool Pathfinder::isArcSegmentPassable(const Object* obj, LocomotorSurfaceTypeMask acceptableSurfaces,
	PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld, Bool blocked)
{
	return !findArcStop(obj, acceptableSurfaces, layer, startWorld, endWorld, blocked, FALSE).stopped;
}

Bool Pathfinder::isBuildingCell(Int x, Int y)
{
	const PathfindCell* cell = getCell(LAYER_GROUND, x, y);
	return cell && cell->getType() == PathfindCell::CELL_OBSTACLE && !cell->hasWallOrGate();
}

Bool Pathfinder::isClosedToDeparture(Int x, Int y)
{
	const PathfindCell* center = getCell(LAYER_GROUND, x, y);
	if (!center || center->getType() != PathfindCell::CELL_CLEAR)
		return FALSE;
	return HouseFringe::blocks(x, y, [this](Int cellX, Int cellY)
	{
		const PathfindCell* cell = getCell(LAYER_GROUND, cellX, cellY);
		if (!cell)
			return HouseFringe::Cover::Closed;
		switch (cell->getType())
		{
			case PathfindCell::CELL_CLEAR:
				return HouseFringe::Cover::Clear;
			case PathfindCell::CELL_OBSTACLE:
				return HouseFringe::obstacleCover(cell->holdsOnlyBuildings());
			case PathfindCell::CELL_CLIFF:
				return HouseFringe::Cover::Cliff;
			default:
				return HouseFringe::Cover::Closed;
		}
	});
}

StartCurve::Stop Pathfinder::getDepartureStop(const Object& guard, LocomotorSurfaceTypeMask acceptableSurfaces,
	const Coord3D& startWorld, const Coord3D& endWorld)
{
	const ArcStop stop = findArcStop(&guard, acceptableSurfaces, LAYER_GROUND, startWorld, endWorld, FALSE, FALSE);
	if (!stop.stopped)
		return StartCurve::Stop::None;
	const Int x = stop.cell.x;
	const Int y = stop.cell.y;
	if (isBuildingCell(x, y))
		return StartCurve::Stop::Building;
	const Bool besideBuilding = isBuildingCell(x - 1, y) || isBuildingCell(x + 1, y) ||
		isBuildingCell(x, y - 1) || isBuildingCell(x, y + 1);
	const PathfindCell* cell = getCell(LAYER_GROUND, x, y);
	if (!besideBuilding || !cell || !cell->getPinched())
		return StartCurve::Stop::Other;
	const ArcStop solid = findArcStop(&guard, acceptableSurfaces, LAYER_GROUND, startWorld, endWorld, FALSE, TRUE);
	const Bool onlyNarrow = !solid.stopped || solid.cell.x != x || solid.cell.y != y;
	return onlyNarrow ? StartCurve::Stop::Building : StartCurve::Stop::Other;
}

Bool Pathfinder::isDepartureSegmentPassable(const Object& guard, LocomotorSurfaceTypeMask acceptableSurfaces,
	const Coord3D& startWorld, const Coord3D& endWorld, ObjectID ownHouse)
{
	const ObjectID ignoredBefore = m_ignoreObstacleID;
	m_ignoreObstacleID = ownHouse;
	const ArcStop stop = findArcStop(&guard, acceptableSurfaces, LAYER_GROUND, startWorld, endWorld, FALSE, FALSE, TRUE);
	m_ignoreObstacleID = ignoredBefore;
	if (stop.stopped && RetailTestCommands::tracesCombat())
	{
		const PathfindCell* cell = getCell(LAYER_GROUND, stop.cell.x, stop.cell.y);
		std::fprintf(stderr, "TEST tight curve refused frame=%u guard=%u house=%u cell=%d,%d type=%d obstacle=%u\n",
			TheGameLogic->getFrame(), static_cast<unsigned>(guard.getID()), static_cast<unsigned>(ownHouse),
			stop.cell.x, stop.cell.y, cell ? static_cast<int>(cell->getType()) : -1,
			cell ? static_cast<unsigned>(cell->getObstacleID()) : 0u);
		std::fflush(stderr);
	}
	return !stop.stopped;
}

Pathfinder::ArcStop Pathfinder::findArcStop(const Object* obj, LocomotorSurfaceTypeMask acceptableSurfaces,
	PathfindLayerEnum layer, const Coord3D& startWorld, const Coord3D& endWorld, Bool blocked, Bool allowPinched, Bool passesBuildingFringes)
{
	ICoord2D current, end;
	if (worldToCell(&startWorld, &current) || worldToCell(&endWorld, &end))
		return {TRUE, {-1, -1}};
	LinePassableStruct info;
	info.obj = obj;
	info.layer = layer;
	info.acceptableSurfaces = acceptableSurfaces;
	getRadiusAndCenter(obj, info.radius, info.centerInCell);
	info.blocked = blocked;
	info.allowPinched = allowPinched;
	info.passesBuildingFringes = passesBuildingFringes;
	info.departingGroup = nullptr;
	const Int stepX = endWorld.x >= startWorld.x ? 1 : -1;
	const Int stepY = endWorld.y >= startWorld.y ? 1 : -1;
	const double lengthX = (static_cast<double>(endWorld.x) - startWorld.x) * stepX;
	const double lengthY = (static_cast<double>(endWorld.y) - startWorld.y) * stepY;
	PathfindCell* from = nullptr;
	for (;;)
	{
		PathfindCell* to = getCell(layer, current.x, current.y);
		if (!to || linePassableCallback(this, from, to, current.x, current.y, &info))
			return {TRUE, current};
		if (current.x == end.x && current.y == end.y)
			return {};
		from = to;
		const double boundaryX = (current.x + (stepX > 0)) * static_cast<double>(PATHFIND_CELL_SIZE);
		const double boundaryY = (current.y + (stepY > 0)) * static_cast<double>(PATHFIND_CELL_SIZE);
		const double crossX = (boundaryX - startWorld.x) * stepX * lengthY;
		const double crossY = (boundaryY - startWorld.y) * stepY * lengthX;
		const Bool advanceX = current.x != end.x && (current.y == end.y || crossX <= crossY);
		const Bool advanceY = current.y != end.y && (current.x == end.x || crossY <= crossX);
		if (advanceX)
			current.x += stepX;
		if (advanceY)
			current.y += stepY;
	}
}

//-----------------------------------------------------------------------------

/**
 * Given two world-space points, check the line of sight between them for any impassible cells.
 * Uses Bresenham line algorithm from www.gamedev.net.
 */
Bool Pathfinder::isGroundPathPassable( Bool isCrusher, const Coord3D& startWorld, PathfindLayerEnum startLayer,
		const Coord3D& endWorld, Int pathDiameter)
{
	GroundPathPassableStruct info;

	info.diameter = pathDiameter;
	info.crusher = isCrusher;

	Int ret = iterateCellsAlongLine(startWorld, endWorld, startLayer, groundPathPassableCallback, (void*)&info);
	return ret == 0;
}

/**
 * Classify the cells under the bridge
 * If 'repaired' is true, bridge is repaired
 * If 'repaired' is false, bridge has been damaged to be impassable
 */
void Pathfinder::changeBridgeState( PathfindLayerEnum layer, Bool repaired)
{
	if (m_layers[layer].isUnused()) return;
	if (m_layers[layer].setDestroyed(!repaired)) {
		m_zoneManager.markZonesDirty();
		if (repaired)
			noteRetailRouteOpening();
	}
}

static CellReach::Footprint cellFootprint(const Object* obj, Int maxRadius)
{
	const auto shape = PathfindReachRules::footprint(obj->getGeometryInfo().getBoundingCircleRadius(),
		0.0f, PATHFIND_CELL_SIZE_F, maxRadius);
	const Real offset = shape.centered ? 0.0f : 0.5f;
	const Coord3D& pos = *obj->getPosition();
	const Int x = REAL_TO_INT_FLOOR(offset + pos.x / PATHFIND_CELL_SIZE_F);
	const Int y = REAL_TO_INT_FLOOR(offset + pos.y / PATHFIND_CELL_SIZE_F);
	return {x, y, shape.radius, shape.centered};
}

CellReach::Footprint Pathfinder::getMemberVictimFootprint(const Object* obj)
{
	return cellFootprint(obj, CellReach::kMemberVictimCap);
}

CellReach::Footprint Pathfinder::getCellFootprint(const Object* obj, Int maxRadius)
{
	return cellFootprint(obj, maxRadius);
}

Bool Pathfinder::isWithinCellReach(const Object* source, const Object* target, Real range)
{
	return getCellFootprint(source).within(getCellFootprint(target), REAL_TO_INT_FLOOR(range / PATHFIND_CELL_SIZE_F));
}

Bool Pathfinder::isWithinStructureCellReach(const Object* source, const Object* target, Real rawAttackRange, Bool standingSingle)
{
	if (!source || !target)
		return FALSE;
	const CellReach::Footprint attacker = cellFootprint(source, standingSingle ? 4 : 2);
	const Int reach = standingSingle
		? CellReach::standingCellReach(rawAttackRange, PATHFIND_CELL_SIZE_F, &WWMath::Ceil)
		: CellReach::meleeCellReach(rawAttackRange, PATHFIND_CELL_SIZE_F, &WWMath::Ceil);
	return isCellFootprintAtStructure(attacker, target, reach,
		standingSingle ? CellReach::StructureCells::Interior : CellReach::StructureCells::Covered);
}

Bool Pathfinder::isCellFootprintAtStructure(const CellReach::Footprint& attacker, const Object* target, Int reach,
	CellReach::StructureCells cells)
{
	auto span = [&](Real center, Real half)
	{
		return cells == CellReach::StructureCells::Interior
			? CellReach::interiorCells(center, half, PATHFIND_CELL_SIZE_F, &WWMath::Floor, &WWMath::Ceil)
			: CellReach::coveredCells(center, half, PATHFIND_CELL_SIZE_F, &WWMath::Floor, &WWMath::Ceil);
	};
	auto within = [&](Real x, Real y, Real halfX, Real halfY)
	{
		const auto xs = span(x, halfX);
		const auto ys = span(y, halfY);
		if (xs.first > xs.last || ys.first > ys.last)
			return false;
		if (cells == CellReach::StructureCells::CoveredAlongside)
			return attacker.sharesEdgeWithCellBounds(xs.first, xs.last, ys.first, ys.last);
		return attacker.withinCellBounds(xs.first, xs.last, ys.first, ys.last, reach);
	};
	BuildingReachRules::PartSpec parts[16];
	const UnsignedInt count = GeometryUpgrade::collectStructureReachParts(*target, parts, 16u);
	if (count == 0u)
	{
		const Coord3D* pos = target->getPosition();
		if (!pos)
			return FALSE;
		const Real radius = target->getGeometryInfo().getBoundingCircleRadius();
		return within(pos->x, pos->y, radius, radius);
	}
	for (UnsignedInt i = 0u; i < count; ++i)
	{
		const BuildingReachRules::PartSpec& part = parts[i];
		Real halfX = part.majorRadius;
		Real halfY = part.majorRadius;
		if (part.kind == BuildingReachRules::ShapeKind::Box)
		{
			halfX = BuildingReachRules::absFloat(part.majorRadius * part.cosAngle) +
				BuildingReachRules::absFloat(part.minorRadius * part.sinAngle);
			halfY = BuildingReachRules::absFloat(part.majorRadius * part.sinAngle) +
				BuildingReachRules::absFloat(part.minorRadius * part.cosAngle);
		}
		if (within(part.centerX, part.centerY, halfX, halfY))
			return TRUE;
	}
	return FALSE;
}

void Pathfinder::getRadiusAndCenter(const Object *obj, Int &iRadius, Bool &center)
{
	if (!obj)
	{
		center = true;
		iRadius = 0;
		return;
	}
	const GeometryInfo& geometry = obj->getGeometryInfo();
	const Bool horde = obj->isKindOf(KINDOF_HORDE);
	const auto footprint = PathfindReachRules::movementFootprint(geometry.getBoundingCircleRadius(),
		obj->getTemplate()->getRotWKObjectData().pathfindDiameter, PATHFIND_CELL_SIZE_F, horde);
	iRadius = footprint.radius;
	center = footprint.centered;
}

Bool Pathfinder::restsInCellCenter(const Object* obj, Bool shapeCentered)
{
	if (!obj || obj->isKindOf(KINDOF_HORDE) || obj->getGeometryInfo().getGeomType() != GEOMETRY_BOX)
		return shapeCentered;
	const GeometryInfo& geometry = obj->getGeometryInfo();
	return PathfindReachRules::restAlignment({0, shapeCentered != FALSE}, obj->getTemplate()->getRotWKObjectData().pathfindDiameter,
		PATHFIND_CELL_SIZE_F, std::min(geometry.getMajorRadius(), geometry.getMinorRadius())).centered;
}

/**
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateGoal( Object *obj, const Coord3D *newGoalPos, PathfindLayerEnum layer)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	if (!ai->isDoingGroundMovement()) {
		// exception:sniped choppers are on ground
		Bool isUnmannedHelicopter = ( obj->isKindOf( KINDOF_PRODUCED_AT_HELIPAD ) && obj->isDisabledByType( DISABLED_UNMANNED  ) ) ;
		if (!isUnmannedHelicopter) {
			updateAircraftGoal(obj, newGoalPos);
			return;
		}
	}

	const PathfindLayerEnum originalLayer = obj->getDestinationLayer();

	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;
	} else {
		doLayer = true;
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true;
		}
	}

	ICoord2D goalCell = *ai->getPathfindGoalCell();

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);

	if (restsInCellCenter(obj, centerInCell)) {
		newCell.x = REAL_TO_INT_FLOOR(newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newGoalPos->y/PATHFIND_CELL_SIZE_F);
	} else {
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newGoalPos->y/PATHFIND_CELL_SIZE_F);
	}
	const auto shape = PathfindReachRules::GoalShape::onGround({radius, centerInCell != FALSE},
		{restsInCellCenter(obj, centerInCell) != FALSE}, layer, doGround);
	if (originalLayer == layer && newCell.x == goalCell.x && newCell.y == goalCell.y &&
		GoalReservationRules::keepGroundGoal(ai->getPathfindGoalShape(), shape)) {
		return;
	}
	removeGoal(obj);

	obj->setDestinationLayer(layer);
	ai->setPathfindGoalCell(newCell, shape);

	const auto reserveCell = [&](PathfindCell* cell, const ICoord2D& index) {
		if (!cell)
			return;
		const ObjectID owner = cell->getGoalUnit();
		if (owner != INVALID_ID && owner != obj->getID() &&
			isSameHorde(obj, TheGameLogic->findObjectByID(owner)))
			cell->shareGoalUnit(obj->getID());
		else
			cell->setGoalUnit(obj->getID(), index);
	};
	shape.visit(newCell.x, newCell.y, [&](Int i, Int j) {
		const ICoord2D cellNdx{i, j};
		if (doLayer)
			reserveCell(getCell(layer, i, j), cellNdx);
		if (doGround)
			reserveCell(getCell(LAYER_GROUND, i, j), cellNdx);
	});
}

/**
 * Updates the goal cell for an ai unit.
 */
void Pathfinder::updateAircraftGoal( Object *obj, const Coord3D *newGoalPos)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	removeGoal(obj);
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	if (ai->isDoingGroundMovement()) {
		return;  // shouldn't really happen, but just in case.
	}

	if (!ai->isAircraftThatAdjustsDestination() && !ai->isPlainFlightMove()) return;

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	if (!getGiantBirdDestinationRadiusAndCenter(obj, radius, centerInCell))
		getRadiusAndCenter(obj, radius, centerInCell);

	if (centerInCell) {
		newCell.x = REAL_TO_INT_FLOOR(newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newGoalPos->y/PATHFIND_CELL_SIZE_F);
	} else {
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newGoalPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newGoalPos->y/PATHFIND_CELL_SIZE_F);
	}
	const PathfindReachRules::GoalShape shape{radius, bool(centerInCell), true, int(LAYER_GROUND), false};
	ai->setPathfindGoalCell(newCell, shape);
	shape.visit(newCell.x, newCell.y, [&](Int i, Int j) {
		if (PathfindCell* cell = getCell(LAYER_GROUND, i, j))
			cell->setGoalAircraft(obj->getID(), ICoord2D{i, j});
	});
}

/**
 * Removes the goal cell for an ai unit.
 * Used for a unit that is going to be moving several times, like following a waypoint path,
 * or intentionally collides with other units (like a car bomb). jba
 */
void Pathfinder::removeGoal( Object *obj)
{
	AIUpdateInterface* ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	const ICoord2D goalCell = *ai->getPathfindGoalCell();
	if (goalCell.x < 0 || goalCell.y < 0)
		return;
	const auto shape = ai->getPathfindGoalShape();
	ai->setPathfindGoalCell(ICoord2D{-1, -1}, {});
	shape.visit(goalCell.x, goalCell.y, [&](Int i, Int j) {
		const ICoord2D index{i, j};
		if (shape.aircraft)
		{
			auto* cell = getCell(LAYER_GROUND, i, j);
			if (cell && cell->getGoalAircraft() == obj->getID())
				cell->setGoalAircraft(INVALID_ID, index);
			return;
		}
		if (shape.ground)
			if (auto* cell = getCell(LAYER_GROUND, i, j))
				cell->removeGoalUnit(obj->getID(), index);
		if (shape.layer != LAYER_GROUND)
			if (auto* cell = getCell(static_cast<PathfindLayerEnum>(shape.layer), i, j))
				cell->removeGoalUnit(obj->getID(), index);
	});
}

/**
 * Updates the position cell for an ai unit.
 */
void Pathfinder::updatePos( Object *obj, const Coord3D *newPos)
{
	if (obj->isKindOf(KINDOF_IMMOBILE))
	{
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady)
		return;

	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai)
		return; // only consider ai objects.

	ICoord2D curCell = *ai->getCurPathfindCell();
	if (obj->isEffectivelyDead() || !ai->isDoingGroundMovement())
	{
		if (curCell.x>=0 && curCell.y>=0)
		{
			removePos(obj);
		}
		return;
	}

	Bool centerInCell;
	Int radius;
	ICoord2D newCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell)
		numCellsAbove++;
	if (restsInCellCenter(obj, centerInCell))
	{
		newCell.x = REAL_TO_INT_FLOOR(newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(newPos->y/PATHFIND_CELL_SIZE_F);
	}
	else
	{
		newCell.x = REAL_TO_INT_FLOOR(0.5f+newPos->x/PATHFIND_CELL_SIZE_F);
		newCell.y = REAL_TO_INT_FLOOR(0.5f+newPos->y/PATHFIND_CELL_SIZE_F);
	}
	if (newCell.x==curCell.x && newCell.y == curCell.y)
	{
		return;
	}

	PathfindLayerEnum layer = obj->getLayer();
	Bool doGround=false;
	Bool doLayer=false;
	if (layer==LAYER_GROUND) {
		doGround = true;	// just have to do ground
	} else {
		doLayer = true; // have to do the layer
		if (TheTerrainLogic->objectInteractsWithBridgeEnd(obj, layer)) {
			doGround = true; // In this case, have to both layer & ground, as they overlap here.
		}
	}

	ai->setCurPathfindCell(newCell);
	Int i,j;
	ICoord2D cellNdx;
	//DEBUG_LOG(("Updating unit pos at cell %d, %d", newCell.x, newCell.y));
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				PathfindCell	*cell = getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
	for (i=newCell.x-radius; i<newCell.x+numCellsAbove; i++) {
		for (j=newCell.y-radius; j<newCell.y+numCellsAbove; j++) {
			PathfindCell	*cell;
			cellNdx.x = i;
			cellNdx.y = j;
			if (doLayer) {
				cell = getCell(layer, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
			if (doGround) {
				cell = getCell(LAYER_GROUND, i, j);
				if (cell) {
					cell->setPosUnit(obj->getID(), cellNdx);
				}
			}
		}
	}
}

/**
 * Removes the position cell flags for an ai unit.
 */
void Pathfinder::removePos( Object *obj)
{
	if (obj->isKindOf(KINDOF_IMMOBILE)) {
		// Only consider mobile.
		return;
	}
	if (!m_isMapReady) return;
	AIUpdateInterface *ai = obj->getAIUpdateInterface();
	if (!ai) return; // only consider ai objects.
	ICoord2D curCell = *ai->getCurPathfindCell();
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathfindLayerEnum layer = obj->getLayer();

	ICoord2D newCell;
	newCell.x = newCell.y = -1;
	ai->setCurPathfindCell(newCell);

	Int i,j;
	ICoord2D cellNdx;
	//DEBUG_LOG(("Updating unit pos at cell %d, %d", newCell.x, newCell.y));
	if (curCell.x>=0 && curCell.y>=0) {
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				cellNdx.x = i;
				cellNdx.y = j;
				PathfindCell	*cell = getCell(layer, i, j);
				if (cell) {
					if (cell->getPosUnit()==obj->getID()) {
						cell->setPosUnit(INVALID_ID, cellNdx);
					}
				}
				if (layer!=LAYER_GROUND) {
					// Remove from the ground, if present.
					cell = getCell(LAYER_GROUND, i, j);
					if (cell) {
						if (cell->getPosUnit()==obj->getID()) {
							cell->setPosUnit(INVALID_ID, cellNdx);
						}
					}
				}
			}
		}
	}
}

/**
 * Removes a mobile unit from the pathfind grid.
 */
void Pathfinder::removeUnitFromPathfindMap(  Object *obj )
{
	removePos(obj);
	removeGoal(obj);
}

Bool Pathfinder::moveAllies(Object *obj, Path *path)
{

#ifdef DO_UNIT_TIMINGS
#pragma MESSAGE("*** WARNING *** DOING DO_UNIT_TIMINGS!!!!")
extern Bool g_UT_startTiming;
if (g_UT_startTiming) return false;
#endif
	if (obj->isKindOf(KINDOF_SUBMARINE))
		return FALSE;
	if (!obj->isKindOf(KINDOF_DOZER) && !obj->isKindOf(KINDOF_HARVESTER) && !obj->isKindOf(KINDOF_PATH_THROUGH_INFANTRY)) {
		if (!path->getBlockedByAlly()) {
			return FALSE;
		}
	}
	LatchRestore<Int> recursiveDepth(m_moveAlliesDepth, m_moveAlliesDepth+1);
	if (m_moveAlliesDepth > 2) {
		return false;
	}

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Int numCellsAbove = radius;
	if (centerInCell) numCellsAbove++;
	PathNode *node;
	ObjectID ignoreId = INVALID_ID;
	if (obj->getAIUpdateInterface()) {
		ignoreId = obj->getAIUpdateInterface()->getIgnoredObstacleID();
	}
	for( node = path->getLastNode(); node && node != path->getFirstNode(); node = node->getPrevious() )	{
		ICoord2D curCell;
		worldToCell(node->getPosition(), &curCell);
		Int i, j;
		for (i=curCell.x-radius; i<curCell.x+numCellsAbove; i++) {
			for (j=curCell.y-radius; j<curCell.y+numCellsAbove; j++) {
				PathfindCell	*cell = getCell(node->getLayer(), i, j);
				if (!cell) {
					continue; // Cell is not on the pathfinding grid
				}

				ObjectID unitId = cell->getPosUnit();
				if (unitId==INVALID_ID) {
					continue;
				}

				if (unitId==obj->getID()) {
					continue;	// It's us.
				}

				if (unitId==ignoreId) {
					continue;	 // It's the one we are ignoring.
				}

				Object *otherObj = TheGameLogic->findObjectByID(unitId);
				if (!otherObj || isSameHorde(obj, otherObj)) {
					continue;
				}

				if (obj->getRelationship(otherObj)!=ALLIES) {
					continue;  // Only move allies.
				}

				if (bothPathThroughEachOther(obj, otherObj) || otherObj->isKindOf(KINDOF_HORDE) ||
					otherObj->isKindOf(KINDOF_MOVE_FOR_NOONE) ||
					otherObj->getLogicModelConditions().test(MODELCONDITION_THROWN_PROJECTILE) ||
					otherObj->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY)) {
					continue;
				}
				if (obj->isKindOf(KINDOF_HORDE) && HordeContain::isHordeMember(otherObj)) {
					continue;
				}

				if (!otherObj->getAI() || otherObj->getAI()->isMoving()) {
					continue;
				}

				if (otherObj->getAI()->isAttacking() || otherObj->getAI()->hasHeldAttack()) {
					continue; // Don't move units that are attacking. [8/14/2003]
				}

				//Kris: Patch 1.01 November 3, 2003
				//Black Lotus exploit fix -- moving while hacking.
				if( otherObj->testStatus( OBJECT_STATUS_IS_USING_ABILITY ) || otherObj->getAI()->isBusy() ) {
					continue; // Packing or unpacking objects for example
				}

				//DEBUG_LOG(("Moving ally"));
				otherObj->getAI()->aiMoveAwayFromUnit(obj, CMD_FROM_AI);
			}
		}
	}
	return true;
}


/**
 * Moves an allied unit out of the path of another unit.
 * Uses A* algorithm.
 */
Path *Pathfinder::getMoveAwayFromPath(Object* obj, Object *otherObj,
											Path *pathToAvoid, Object *otherObj2, Path *pathToAvoid2)
{
	if (!m_isMapReady)
		return nullptr; // Should always be ok.

#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	Bool otherCenter;
	Int otherRadius;
	getRadiusAndCenter(otherObj, otherRadius, otherCenter);

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;

	m_zoneManager.setAllPassable();

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!restsInCellCenter(obj, centerInCell)) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() );
	if (!parentCell)
		return nullptr;

	if (!obj->getAIUpdateInterface()) // shouldn't happen, but can't move it without an ai.
		return nullptr; 

	const LocomotorSet& locomotorSet = obj->getAIUpdateInterface()->getLocomotorSet();

	m_isTunneling = false;
	if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell ) == false) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	TCheckMovementInfo info;
	info.cell = startCellNdx;
	info.layer = obj->getLayer();
	info.centerInCell = centerInCell;
	info.radius = radius;
	info.considerTransient = false;
	info.acceptableSurfaces = locomotorSet.getValidSurfaces();
	if (!checkForMovement(obj, info) || info.enemyFixed) {
		m_isTunneling = true; // We can't move from our current location.  So relax the constraints.
	}

	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind(nullptr);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Int avoidRadius = radius;
	Bool avoidCenter = centerInCell;
	Int otherAvoidRadius = otherRadius;
	Bool otherAvoidCenter = otherCenter;
	const Bool objIsHorde = obj && (obj->isKindOf(KINDOF_HORDE) || obj->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND));
	const Bool otherIsHorde = otherObj && (otherObj->isKindOf(KINDOF_HORDE) || otherObj->isKindOf(KINDOF_LARGE_RECTANGLE_PATHFIND));
	if (objIsHorde && otherIsHorde)
	{
		const Int hordeRadius = REAL_TO_INT_FLOOR(obj->getGeometryInfo().getMajorRadius() / PATHFIND_CELL_SIZE_F);
		if (hordeRadius > avoidRadius)
		{
			avoidRadius = hordeRadius;
			avoidCenter = true;
		}
		const Int otherHordeRadius = REAL_TO_INT_FLOOR(otherObj->getGeometryInfo().getMajorRadius() / PATHFIND_CELL_SIZE_F);
		if (otherHordeRadius > otherAvoidRadius)
		{
			otherAvoidRadius = otherHordeRadius;
			otherAvoidCenter = true;
		}
	}

	Real boxHalfWidth = avoidRadius*PATHFIND_CELL_SIZE_F - (PATHFIND_CELL_SIZE_F/4.0f);
	if (avoidCenter) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;
	boxHalfWidth += otherAvoidRadius*PATHFIND_CELL_SIZE_F;
	if (otherAvoidCenter) boxHalfWidth+=PATHFIND_CELL_SIZE_F/2;

	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Region2D bounds;
		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), restsInCellCenter(obj, centerInCell), cellCenter, parentCell->getLayer());
		bounds.lo.x = cellCenter.x-boxHalfWidth;
		bounds.lo.y = cellCenter.y-boxHalfWidth;
		bounds.hi.x = cellCenter.x+boxHalfWidth;
		bounds.hi.y = cellCenter.y+boxHalfWidth;
		PathNode *node;
		Bool overlap = false;

		if (pathToAvoid) {
			for( node = pathToAvoid->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
				Coord2D start, end;
				start = node->getPosition()->asCoord2D();
				end = node->getNextOptimized()->getPosition()->asCoord2D();
				if (LineInRegion(&start, &end, &bounds)) {
					overlap = true;
					break;
				}
			}
		} else if (otherObj) {
			Coord2D pos = otherObj->getPosition()->asCoord2D();
			if (LineInRegion(&pos, &pos, &bounds)) {
				overlap = true;
			}
		}

		if (!overlap && pathToAvoid2) {
			for( node = pathToAvoid2->getFirstNode(); node && node->getNextOptimized(); node = node->getNextOptimized() )	{
				Coord2D start, end;
				start = node->getPosition()->asCoord2D();
				end = node->getNextOptimized()->getPosition()->asCoord2D();
				if (LineInRegion(&start, &end, &bounds)) {
					overlap = true;
					break;
				}
			}
		}
		if (!overlap) {
			if (startCellNdx.x == parentCell->getXIndex() && startCellNdx.y == parentCell->getYIndex()) {
				// we didn't move. Always move at least 1 cell. jba.
				overlap = true;
			}
		}
		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		if (!overlap && checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			if (false && TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *newPath = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return newPath;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		checkChangeLayers(parentCell);
		checkScaleWallTransitions(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, obj);

		examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);

	}

#if defined(RTS_DEBUG)
	debugShowSearch(true);
#endif

	DEBUG_LOG(("%d getMoveAwayFromPath pathfind failed --", TheGameLogic->getFrame()));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));

	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
	}
	return nullptr;
}


std::vector<ICoord2D> Pathfinder::getCellsAhead(const Coord3D& from, const Coord3D& to)
{
	std::vector<ICoord2D> cells;
	iterateCellsAlongLine(from, to, LAYER_GROUND, [](Pathfinder*, PathfindCell*, PathfindCell*, Int x, Int y, void* found) -> Int
	{
		static_cast<std::vector<ICoord2D>*>(found)->push_back({x, y});
		return 0;
	}, &cells);
	if (!cells.empty())
		cells.erase(cells.begin());
	return cells;
}

Path* Pathfinder::getGuardStepAsidePath(const Object& guard, const Object& newborn, const std::vector<ObjectID>& siblings)
{
	const AIUpdateInterface* ai = guard.getAIUpdateInterface();
	if (!m_isMapReady || !ai)
		return nullptr;

	const auto place = [](const Object& object)
	{
		return GuardStepAside::Point{object.getPosition()->x, object.getPosition()->y};
	};
	const auto body = [this](const Object& object)
	{
		Int radius;
		Bool center;
		getRadiusAndCenter(&object, radius, center);
		return PathfindReachRules::Footprint{radius, center != FALSE};
	};
	GuardStepAside::Request request{place(guard), body(guard), place(newborn), body(newborn), {}};
	for (ObjectID id : siblings)
	{
		const Object* sibling = TheGameLogic->findObjectByID(id);
		const AIUpdateInterface* siblingAI = sibling ? sibling->getAIUpdateInterface() : nullptr;
		if (!siblingAI || sibling == &guard || sibling == &newborn)
			continue;
		const ICoord2D goal = *siblingAI->getPathfindGoalCell();
		const auto& shape = siblingAI->getPathfindGoalShape();
		if (goal.x >= 0 && goal.y >= 0 && !shape.aircraft)
			request.claims.push_back({{goal.x, goal.y}, {shape.radius, shape.centered}});
	}

	const LocomotorSurfaceTypeMask surfaces = ai->getLocomotorSet().getValidSurfaces();
	const Bool crusher = guard.getCrusherLevel() > 0;
	const auto groundAt = [&](Int x, Int y)
	{
		PathfindCell* cell = getCell(LAYER_GROUND, x, y);
		if (!cell)
			return GuardStepAside::Ground::Closed;
		return GuardStepAside::groundOf({
			.obstacle = cell->getType() == PathfindCell::CELL_OBSTACLE,
			.wallOrGate = cell->hasWallOrGate() != FALSE,
			.forbidden = isBlockedForHuman(*cell, &guard) != FALSE,
			.passable = validMovementPosition(crusher, surfaces, cell, nullptr, &guard) != FALSE});
	};
	const std::vector<GuardStepAside::Cell> way = GuardStepAside::findWay(request, groundAt);
	if (way.empty())
		return nullptr;

	m_zoneManager.setAllPassable();
	Path* path = newInstance(Path);
	for (auto cell = way.rbegin(); cell != way.rend(); ++cell)
	{
		Coord3D position;
		adjustCoordToCell(cell->x, cell->y, request.guardBody.centered, position, LAYER_GROUND);
		path->prependNode(&position, LAYER_GROUND);
	}
	path->prependNode(guard.getPosition(), LAYER_GROUND);
	path->optimizeStepAside(guard, surfaces);
	return path;
}

/** Patch to the exiting path from the current position, either because we became blocked,
  or because we had to move off the path to avoid other units. */
Path *Pathfinder::patchPath( const Object *obj, const LocomotorSet& locomotorSet,
		Path *originalPath, Bool blocked )
{
	//CRCDEBUG_LOG(("Pathfinder::patchPath()"));
#ifdef DEBUG_LOGGING
	Int startTimeMS = ::GetTickCount();
#endif
	if (originalPath==nullptr) return nullptr;
	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	m_zoneManager.setAllPassable();

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	const Int cellLimit = TheGlobalData->m_maxCellsPatchPath;
	Int cellCount = 0;

	Coord3D currentPosition = *obj->getPosition();

	// determine start cell
	ICoord2D startCellNdx;
	Coord3D startPos = *obj->getPosition();
	if (!restsInCellCenter(obj, centerInCell)) {
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
		startPos.x += PATHFIND_CELL_SIZE_F*0.5f;
	}
	worldToCell(&startPos, &startCellNdx);
	//worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &currentPosition);
	if (parentCell == nullptr)
		return nullptr;
	if (!obj->getAIUpdateInterface()) {
		return nullptr; // shouldn't happen, but can't move it without an ai.
	}

	m_isTunneling = false;

	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind( nullptr);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

#if defined(RTS_DEBUG)
	extern void addIcon(const Coord3D *pos, Real width, Int numFramesDuration, RGBColor color);
	if (TheGlobalData->m_debugAI)
	{
		RGBColor color;
		color.setFromInt(0);
		addIcon(nullptr, 0,0,color);
	}
#endif

	PathNode *startNode;
	Coord3D goalPos = *originalPath->getLastNode()->getPosition();
	Real goalDeltaSqr = sqr(goalPos.x-currentPosition.x) + sqr(goalPos.y - currentPosition.y);
	for( startNode = originalPath->getLastNode(); startNode != originalPath->getFirstNode(); startNode = startNode->getPrevious() )	{
		if (startNode->isGeneratedArc())
			continue;
		ICoord2D cellCoord;
		worldToCell(startNode->getPosition(), &cellCoord);
		TCheckMovementInfo info;
		info.cell = cellCoord;
		info.layer = startNode->getLayer();
		info.centerInCell = centerInCell;
		info.radius = radius;
		info.considerTransient = blocked;
		info.acceptableSurfaces = locomotorSet.getValidSurfaces();
#if defined(RTS_DEBUG)
		if (TheGlobalData->m_debugAI) {
			RGBColor color;
			color.setFromInt(0);
			color.green = 1;
			addIcon(startNode->getPosition(), PATHFIND_CELL_SIZE_F*0.5f, 100, color);
		}
#endif
		Int dx = cellCoord.x-startCellNdx.x;
		Int dy = cellCoord.y-startCellNdx.y;
		if (dx<-2 || dx>2) info.considerTransient = false;
		if (dy<-2 || dy>2) info.considerTransient = false;
		if (!checkForMovement(obj, info)) {
			break;
		}
		if (info.allyFixedCount || info.enemyFixed) {
			break;	// Don't patch through cells that are occupied.
		}
		Real curSqr = sqr(startNode->getPosition()->x-currentPosition.x) + sqr(startNode->getPosition()->y - currentPosition.y);
		if (curSqr < goalDeltaSqr) {
			goalPos = *startNode->getPosition();
			goalDeltaSqr = curSqr;
		}

	}
	if (startNode == originalPath->getLastNode()) {
		{
			parentCell->releaseInfo();
		}
		return nullptr; // no open nodes.
	}
	PathfindCell *candidateGoal;
	candidateGoal = getCell(LAYER_GROUND, &goalPos); // just using for cost estimates.
	ICoord2D goalCellNdx;
	worldToCell(&goalPos, &goalCellNdx);
	if (!candidateGoal->allocateInfo(goalCellNdx)) {
		{
			parentCell->releaseInfo();
		}
		return nullptr;
	}

	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), restsInCellCenter(obj, centerInCell), cellCenter, parentCell->getLayer());
		PathNode *matchNode;
		Bool found = false;
		for( matchNode = originalPath->getLastNode(); matchNode != startNode; matchNode = matchNode->getPrevious() )	{
			if (matchNode->isGeneratedArc())
				continue;
			if (cellCenter.x == matchNode->getPosition()->x && cellCenter.y == matchNode->getPosition()->y)	{
				found = true;
				break;
			}
		}
		if (found ) {
			// success - found a path to the goal
			if ( TheGlobalData->m_debugAI)
				debugShowSearch(true);
			m_isTunneling = false;
			// construct and return path
			Path *path = newInstance(Path);
			PathNode *node;
			for( node = originalPath->getLastNode(); node != matchNode; node = node->getPrevious() )	{
				if (!node->isGeneratedArc())
					path->prependNode(node->getPosition(), node->getLayer());
			}
			prependCells(path, obj->getPosition(), parentCell, restsInCellCenter(obj, centerInCell));

			// cleanup the path by checking line of sight
			path->optimize(obj, locomotorSet.getValidSurfaces(), blocked);
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
				candidateGoal->releaseInfo();
			}

			return path;
		}
		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (cellCount < cellLimit) {
			checkChangeLayers(parentCell);
			checkScaleWallTransitions(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, obj);
			cellCount += examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);
		}
	}

	DEBUG_LOG(("%d patchPath Pathfind failed --", TheGameLogic->getFrame()));
	DEBUG_LOG(("Unit '%s', time %f", obj->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));

#if defined(RTS_DEBUG)
	if (TheGlobalData->m_debugAI) {
		debugShowSearch(true);
	}
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		candidateGoal->releaseInfo();
	}
	return nullptr;
}


/** Find a short, valid path to a location that obj can attack victim from.  */
Path* Pathfinder::findSiegeFiringCell(const Object* obj, const LocomotorSet& locomotorSet, const Coord3D* from,
	const Object* victim, const Coord3D* victimPos, const Weapon* weapon)
{
	const auto retreat = weapon->findSiegeRetreat(obj, victim);
	if (!retreat)
		return nullptr;
	Int radius;
	Bool centerInCell;
	getRadiusAndCenter(obj, radius, centerInCell);
	Coord3D shifted = *obj->getPosition();
	shifted.x += 0.5f * PATHFIND_CELL_SIZE_F;
	shifted.y += 0.5f * PATHFIND_CELL_SIZE_F;
	ICoord2D start;
	ICoord2D victimCell;
	FiringCell firing;
	worldToCell(&shifted, &start);
	worldToCell(victim->getPosition(), &victimCell);
	worldToCell(&retreat->entry, &firing.entry);
	firing.victimIsBuilding = retreat->fromBuilding;
	if (!getCell(LAYER_GROUND, victimCell.x, victimCell.y) || !getCell(LAYER_GROUND, start.x, start.y))
		return nullptr;
	const Bool rests = restsInCellCenter(obj, centerInCell);
	const Bool checkView = !victim->isSignificantlyAboveTerrain();
	firing.accepts = [&](Int x, Int y) {
		Coord3D position;
		adjustCoordToCell(x, y, rests, position, LAYER_GROUND);
		return BuildingReachRules::siegeGoalLeavesPlace({obj->getPosition()->x, obj->getPosition()->y}, {position.x, position.y}) &&
			weapon->isGoalPosWithinAttackRange(obj, &position, victim, victimPos) &&
			checkDestination(obj, x, y, LAYER_GROUND, radius, centerInCell) &&
			!(checkView && isAttackViewBlockedByObstacle(obj, position, victim, *victimPos));
	};
	return findSearchedRoute(const_cast<Object*>(obj), locomotorSet, from, start, victimCell, LAYER_GROUND,
		centerInCell, radius, nullptr, &firing);
}

Path *Pathfinder::findAttackPath( const Object *obj, const LocomotorSet& locomotorSet, const Coord3D *from,
		const Object *victim, const Coord3D* victimPos, const Weapon *weapon )
{
	if (FeatureFence::enabled() && obj)
		FeatureFence::note(FeatureFence::FenceEvent::Path, obj->getID(),
			victim ? victim->getID() : INVALID_ID, victim ? victim->getPosition() : victimPos);
	RetailLogicBenchmark::Scope benchmarkScope(RetailLogicBenchmark::Subsystem::Pathfinding);
	if (!m_isMapReady)
		return nullptr; // Should always be ok.

	if (Path* siege = findSiegeFiringCell(obj, locomotorSet, from, victim, victimPos, weapon))
		return siege;

	Bool isCrusher = obj ? obj->getCrusherLevel() > 0 : false;
	Int radius;
	Bool centerInCell;
	getRadiusAndCenter(obj, radius, centerInCell);

	// Quick check:  See if moving couple of cells towards the victim will work.
	{
		Coord3D curPos = *obj->getPosition();
		Coord3D goalPos = victim?*victim->getPosition():*victimPos;
		Coord3D delta;
		delta.set(goalPos.x-curPos.x, goalPos.y-curPos.y, 0);
		delta.normalize();
		delta.x *= PATHFIND_CELL_SIZE_F;
		delta.y *= PATHFIND_CELL_SIZE_F;
		Int i;
		for (i=1; i<10; i++) {
			Coord3D testPos = curPos;
			testPos.x += delta.x*i*0.5f;
			testPos.y += delta.y*i*0.5f;

			ICoord2D cellNdx;
			worldToCell(&testPos, &cellNdx);
			PathfindCell *aCell = getCell(obj->getLayer(), cellNdx.x, cellNdx.y);
			if (!aCell)
				break;

			if (!validMovementPosition(isCrusher, locomotorSet.getValidSurfaces(), aCell))
				break;

			if (!checkDestination(obj, cellNdx.x, cellNdx.y, obj->getLayer(), radius, centerInCell))
				break;

			if (!weapon->isGoalPosWithinAttackRange(obj, &testPos, victim, victimPos))
				continue;

			if (isAttackViewBlockedByObstacle(obj, testPos, victim, *victimPos))
				continue;

			// return path.
			Path *path = newInstance(Path);
			path->prependNode( &testPos, obj->getLayer() );
			path->prependNode( &curPos, obj->getLayer() );
			path->getFirstNode()->setNextOptimized(path->getFirstNode()->getNext());
			if (TheGlobalData->m_debugAI==AI_DEBUG_PATHS) {
				setDebugPath(path);
			}
			return path;
		}
	}

	const Int attackCellLimit = TheGlobalData->m_maxCellsFindAttackPath;

	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}
	m_zoneManager.clearPassableFlags();
	Path *hPat = findClosestHierarchicalPath(isHuman, locomotorSet, from, victimPos, isCrusher);
	if (hPat) {
		deleteInstance(hPat);
	}	else {
		m_zoneManager.setAllPassable();
	}

	Int cellCount = 0;

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));

	Int attackDistance = weapon->getAttackDistance(obj, victim, victimPos);
	attackDistance += 3*PATHFIND_CELL_SIZE;

		// determine start cell
	ICoord2D startCellNdx;
	Coord3D objPos = *obj->getPosition();
	// since worldtocell truncates, add.
	if (centerInCell) {
		objPos.x += PATHFIND_CELL_SIZE_F/2.0f;
		objPos.y += PATHFIND_CELL_SIZE_F/2.0f;
	}

	if (!obj->getAIUpdateInterface()) // shouldn't happen, but can't move without an ai.
		return nullptr;

	worldToCell(&objPos, &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), &objPos );
	if (!parentCell)
		return nullptr;

	if (!parentCell->allocateInfo(startCellNdx))
		return nullptr;

	const PathfindCell *startCell = parentCell;
	parentCell->startPathfind(nullptr);

	// determine start cell
	ICoord2D victimCellNdx;
	worldToCell(victim ? victim->getPosition() : victimPos, &victimCellNdx);

	// determine goal cell
	PathfindCell *goalCell = getCell( LAYER_GROUND, victimCellNdx.x, victimCellNdx.y );
	if (!goalCell)
		return nullptr;

 	if (!goalCell->allocateInfo(victimCellNdx)) {
		return nullptr;
	}

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	PathfindCell *closestCell = nullptr;
	Real closestDistanceSqr = FLT_MAX;
	Bool checkLOS = false;
	if (!victim) {
		checkLOS = true;
	}
	if (victim && !victim->isSignificantlyAboveTerrain()) {
		checkLOS = true;
	}
	const auto siegeRetreat = weapon->findSiegeRetreat(obj, victim);
	const Bool leavesABuilding = siegeRetreat && siegeRetreat->fromBuilding;

	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), restsInCellCenter(obj, centerInCell), cellCenter, parentCell->getLayer());

		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		if (weapon->isGoalPosWithinAttackRange(obj, &cellCenter, victim, victimPos) &&
			checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// check line of sight.
			Bool viewBlocked = false;
			if (checkLOS)
			{
				viewBlocked = isAttackViewBlockedByObstacle(obj, cellCenter, victim, *victimPos);
			}
			if (startCell == parentCell) {
				// We never want to accept our starting cell.
				// If we could attack from there, we wouldn't be calling
				// FindAttackPath.  Usually happens cause the cell is valid for attack, but
				// a point near the cell center isn't, and that happens to be where the
				// attacker is standing, and it's too close to move to.
				viewBlocked = true;
			} else {
				// If through some unfortunate rounding, we end up moving near ourselves,
				// don't want it.
				Coord3D cellPos;
				adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), restsInCellCenter(obj, centerInCell), cellPos, parentCell->getLayer());
				Real dx = (cellPos.x - objPos.x);
				Real dy = (cellPos.y - objPos.y);
				if (sqr(dx) + sqr(dy) < sqr(PATHFIND_CELL_SIZE_F*0.5f)) {
					viewBlocked = true;
				}
				const Coord3D& standing = *obj->getPosition();
				if (leavesABuilding && !BuildingReachRules::siegeGoalLeavesPlace({standing.x, standing.y}, {cellPos.x, cellPos.y}))
					viewBlocked = true;
			}
			if (!viewBlocked)
			{
				// success - found a path to the goal
				Bool show = TheGlobalData->m_debugAI;
	#ifdef INTENSE_DEBUG
				Int count = 0;
				PathfindCell *cur;
				for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
					count++;
				}
				if (count>1000) {
					show = true;
					DEBUG_LOG(("FAP cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
	#ifdef STATE_MACHINE_DEBUG
					if( obj->getAIUpdateInterface() )
					{
						DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
					}
	#endif
					TheScriptEngine->AppendDebugMessage("Big Attack path", false);
				}
	#endif
				if (show)
					debugShowSearch(true);

				// put parent cell onto closed list - its evaluation is finished
				parentCell->putOnClosedList( m_closedList );

				if (obj->isKindOf(KINDOF_VEHICLE)) {
					// Strip backwards.
					PathfindCell *lastBlocked = nullptr;
					PathfindCell *cur = parentCell;
					Bool useLargeRadius = false;
					Int cellLimit = 12; // Magic number, yes I know - jba.   It is about 4 * size of an average vehicle width (3 cells) [8/15/2003]
					PathfindCycleGuard vehicleCycleGuard(PathfindCellInfo::capacity());
					while (cur) {
						if (!vehicleCycleGuard.step()) {
							static bool warned = false;
							if (!warned) {
								warned = true;
								std::fprintf(stderr, "PATHFIND_PARENT_CYCLE site=vehicleStrip limit=%u\n", PathfindCellInfo::capacity());
								std::fflush(stderr);
							}
							break;
						}
						cellLimit--;
						if (cellLimit<0) {
							break;
						}
						TCheckMovementInfo info;
						info.cell.x = cur->getXIndex();
						info.cell.y = cur->getYIndex();
						info.layer = cur->getLayer();
						if (useLargeRadius) {
							info.centerInCell = centerInCell;
							info.radius = radius;
						} else {
							info.centerInCell = true;
							info.radius = 0;
						}
						info.considerTransient = false;
						info.acceptableSurfaces = locomotorSet.getValidSurfaces();
						PathfindCell	*cell = getCell(info.layer,info.cell.x,info.cell.y);
						Bool unitIdle = false;
						if (cell) {
							ObjectID posUnit = cell->getPosUnit();
							Object *unit = TheGameLogic->findObjectByID(posUnit);
							if (unit && unit->getAI() && unit->getAI()->isIdle()) {
								unitIdle = true;
							}
						}
						Bool checkMovement = checkForMovement(obj, info);
						Bool blockedByEnemy = info.enemyFixed;
						Bool blockedByAllies = info.allyFixedCount || info.allyGoal;
						if (unitIdle) {
							// If the unit present is idle, it doesn't block allies. [8/18/2003]
							blockedByAllies = false;
						}


						if (!checkMovement || blockedByEnemy || blockedByAllies) {
							lastBlocked = cur;
							useLargeRadius = true;
						} else {
							useLargeRadius = false;
						}
						cur = cur->getParentCell();
					}
					if (lastBlocked) {
						parentCell = lastBlocked;
						if (lastBlocked->getParentCell()) {
							parentCell = lastBlocked->getParentCell();
						}
					}
				}
				// construct and return path
				Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
				{
					cleanOpenAndClosedLists();
					parentCell->releaseInfo();
					goalCell->releaseInfo();
				}
				return path;
			}
		}
		if (checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(), parentCell->getLayer(), radius, centerInCell)) {
			if (validMovementPosition( isCrusher, locomotorSet.getValidSurfaces(), parentCell )) {
				Real dx = IABS(victimCellNdx.x-parentCell->getXIndex());
				Real dy = IABS(victimCellNdx.y-parentCell->getYIndex());
				Real distSqr = dx*dx+dy*dy;
				if (distSqr < closestDistanceSqr) {
					closestCell = parentCell;
					closestDistanceSqr = distSqr;
				}
			}
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		if (cellCount < attackCellLimit) {
			checkChangeLayers(parentCell);
			checkScaleWallTransitions(parentCell, goalCell, locomotorSet, isHuman, centerInCell, radius, obj);
			cellCount += examineNeighboringCells(parentCell, goalCell, locomotorSet, isHuman, centerInCell,
				radius, startCellNdx, obj, attackDistance);
		}

	}

#ifdef INTENSE_DEBUG
	DEBUG_LOG(("obj %s %x", obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
	if( obj->getAIUpdateInterface() )
	{
		DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
	}
#endif
	debugShowSearch(true);
	TheScriptEngine->AppendDebugMessage("Overflowed attack path", false);
#endif
#if 0
	if (closestCell) {
		// construct and return path
		Path *path = buildActualPath( obj, locomotorSet, obj->getPosition(), closestCell, centerInCell, false);
		cleanOpenAndClosedLists();
		return path;
	}
#if defined(RTS_DEBUG)
	DEBUG_LOG(("%d (%d cells) Attack Pathfind failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), cellCount, from->x, from->y, victim->getPosition()->x, victim->getPosition()->y));
	DEBUG_LOG(("Unit '%s', attacking '%s' time %f", obj->getTemplate()->getName().str(),  victim->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
		goalCell->releaseInfo();
	}
	return nullptr;
}

/** Find a short, valid path to a location that is safe from the repulsors.  */
Path *Pathfinder::findSafePath( const Object *obj, const LocomotorSet& locomotorSet,
		const Coord3D *from, const Coord3D* repulsorPos1, const Coord3D* repulsorPos2, Real repulsorRadius)
{
	//CRCDEBUG_LOG(("Pathfinder::findSafePath()"));
	if (m_isMapReady == false) return nullptr; // Should always be ok.
#if defined(RTS_DEBUG)
//	Int startTimeMS = ::GetTickCount();
#endif

	const Int MAX_CELLS = MAX_SAFE_PATH_CELL_COUNT; // this is a rather expensive operation, so limit the search.

	Bool centerInCell;
	Int radius;
	getRadiusAndCenter(obj, radius, centerInCell);
	Real repulsorDistSqr = repulsorRadius*repulsorRadius;
	Int cellCount = 0;
	Bool isHuman = true;
	if (obj && obj->getControllingPlayer() && (obj->getControllingPlayer()->getPlayerType()==PLAYER_COMPUTER)) {
		isHuman = false; // computer gets to cheat.
	}

	DEBUG_ASSERTCRASH(m_openList.empty() && m_closedList.empty(), ("Dangling lists."));
	// create unique "mark" values for open and closed cells for this pathfind invocation

	m_zoneManager.setAllPassable();
	// determine start cell
	ICoord2D startCellNdx;
	worldToCell(obj->getPosition(), &startCellNdx);
	PathfindCell *parentCell = getClippedCell( obj->getLayer(), obj->getPosition() );
	if (parentCell == nullptr)
		return nullptr;
	if (!obj->getAIUpdateInterface()) {
		return nullptr; // shouldn't happen, but can't move it without an ai.
	}
	if (!parentCell->allocateInfo(startCellNdx)) {
		return nullptr;
	}
	parentCell->startPathfind( nullptr);

	// initialize "open" list to contain start cell
	{
		m_openList.reset();
		parentCell->putOnSortedOpenList(m_openList);
	}

	// "closed" list is initially empty
	m_closedList.reset();

	//
	// Continue search until "open" list is empty, or
	// until goal is found.
	//

	Real farthestDistanceSqr = 0;

	while( !m_openList.empty() )
	{
		// take head cell off of open list - it has lowest estimated total path cost
		parentCell = m_openList.getHead();
		parentCell->removeFromOpenList(m_openList);

		Coord3D cellCenter;
		adjustCoordToCell(parentCell->getXIndex(), parentCell->getYIndex(), restsInCellCenter(obj, centerInCell), cellCenter, parentCell->getLayer());

		///@todo - Adjust cost intersecting path - closer to front is more expensive. jba.
		Real dx = cellCenter.x-repulsorPos1->x;
		Real dy = cellCenter.y-repulsorPos1->y;
		Bool ok = false;
		Real distSqr = dx*dx+dy*dy;
		dx = cellCenter.x-repulsorPos2->x;
		dy = cellCenter.y-repulsorPos2->y;
		Real distSqr2 = dx*dx+dy*dy;
		if (distSqr2<distSqr) {
			distSqr = distSqr2;
		}
		if (distSqr>repulsorDistSqr) {
			ok = true;
		}
		if (m_openList.empty() && cellCount>0) {
			ok = true; // exhausted the search space, just take the last cell.
		}
		if (distSqr > farthestDistanceSqr) {
			farthestDistanceSqr = distSqr;
			if (cellCount > MAX_CELLS) {
#ifdef INTENSE_DEBUG
				DEBUG_LOG(("Took intermediate path, dist %f, goal dist %f", WWMath::SqrtOrigin(farthestDistanceSqr), repulsorRadius));
#endif
				ok = true; // Already a big search, just take this one.
			}
		}
		if ( ok &&
			checkDestination(obj, parentCell->getXIndex(), parentCell->getYIndex(),
				parentCell->getLayer(), radius, centerInCell)) {
			// success - found a path to the goal
			Bool show = TheGlobalData->m_debugAI;
#ifdef INTENSE_DEBUG
			Int count = 0;
			PathfindCell *cur;
			for (cur = m_closedList.getHead(); cur; cur=cur->getNextOpen()) {
				count++;
			}
			if (count>2000) {
				show = true;
				DEBUG_LOG(("cells %d obj %s %x", count, obj->getTemplate()->getName().str(), obj));
#ifdef STATE_MACHINE_DEBUG
				if( obj->getAIUpdateInterface() )
				{
					DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
				}
#endif
				TheScriptEngine->AppendDebugMessage("Big Safe path", false);
			}
#endif
			if (show)
				debugShowSearch(true);
#if defined(RTS_DEBUG)
			//DEBUG_LOG(("Attack path took %d cells, %f sec", cellCount, (::GetTickCount()-startTimeMS)/1000.0f));
#endif
			// construct and return path
			Path *path = buildActualPath( obj, locomotorSet.getValidSurfaces(), obj->getPosition(), parentCell, centerInCell, false);
			{
				cleanOpenAndClosedLists();
				parentCell->releaseInfo();
			}
			return path;
		}

		// put parent cell onto closed list - its evaluation is finished
		parentCell->putOnClosedList( m_closedList );

		checkChangeLayers(parentCell);
		checkScaleWallTransitions(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, obj);

		cellCount += examineNeighboringCells(parentCell, nullptr, locomotorSet, isHuman, centerInCell, radius, startCellNdx, obj, NO_ATTACK);

	}

#ifdef INTENSE_DEBUG
	DEBUG_LOG(("obj %s %x count %d", obj->getTemplate()->getName().str(), obj, cellCount));
#ifdef STATE_MACHINE_DEBUG
	if( obj->getAIUpdateInterface() )
	{
		DEBUG_LOG(("State %s",  obj->getAIUpdateInterface()->getCurrentStateName().str()));
	}
#endif
	TheScriptEngine->AppendDebugMessage("Overflowed Safe path", false);
#endif
#if 0
#if defined(RTS_DEBUG)
	DEBUG_LOG(("%d (%d cells) Attack Pathfind failed from (%f,%f) to (%f,%f) --", TheGameLogic->getFrame(), cellCount, from->x, from->y, victim->getPosition()->x, victim->getPosition()->y));
	DEBUG_LOG(("Unit '%s', attacking '%s' time %f", obj->getTemplate()->getName().str(),  victim->getTemplate()->getName().str(), (::GetTickCount()-startTimeMS)/1000.0f));
#endif
#endif
#ifdef DUMP_PERF_STATS
	TheGameLogic->incrementOverallFailedPathfinds();
#endif
	m_isTunneling = false;
	{
		cleanOpenAndClosedLists();
		parentCell->releaseInfo();
	}
	return nullptr;
}

//-----------------------------------------------------------------------------
void Pathfinder::crc( Xfer *xfer )
{
	CRCDEBUG_LOG(("Pathfinder::crc() on frame %d", TheGameLogic->getFrame()));
	CRCDEBUG_LOG(("beginning CRC: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferUser( &m_extent, sizeof(IRegion2D) );
	CRCDEBUG_LOG(("m_extent: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferBool( &m_isMapReady );
	CRCDEBUG_LOG(("m_isMapReady: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferBool( &m_isTunneling );
	CRCDEBUG_LOG(("m_isTunneling: %8.8X", ((XferCRC *)xfer)->getCRC()));

	Int obsolete1 = 0;
	xfer->xferInt( &obsolete1 );

	CRCDEBUG_LOG(("m_ignoreObstacleID: %8.8X", ((XferCRC *)xfer)->getCRC()));

	xfer->xferUser(m_queuedPathfindRequests, sizeof(ObjectID)*PATHFIND_QUEUE_LEN);
	CRCDEBUG_LOG(("m_queuedPathfindRequests: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_queuePRHead);
	CRCDEBUG_LOG(("m_queuePRHead: %8.8X", ((XferCRC *)xfer)->getCRC()));
	xfer->xferInt(&m_queuePRTail);
	CRCDEBUG_LOG(("m_queuePRTail: %8.8X", ((XferCRC *)xfer)->getCRC()));

	{
		UnsignedInt count = static_cast<UnsignedInt>(m_retailWallPieces.size());
		xfer->xferUnsignedInt(&count);
		for (ObjectID id : m_retailWallPieces)
			xfer->xferObjectID(&id);
	}

	xfer->xferReal(&m_wallHeight);
	CRCDEBUG_LOG(("m_wallHeight: %8.8X", ((XferCRC *)xfer)->getCRC()));
	Int cellsAllocated = 0;
	xfer->xferInt(&cellsAllocated);
	CRCDEBUG_LOG(("m_cumulativeCellsAllocated: %8.8X", ((XferCRC *)xfer)->getCRC()));
	{
		xfer->xferUnsignedInt(&m_retailRouteRevision);
		xfer->xferIRegion2D(&m_logicalExtent);
		Real wadeDepth = TheAI->getAiData()->m_wadeWaterDepth;
		xfer->xferReal(&wadeDepth);
		if (m_zoneManager.hasDeepWater())
		{
			Real deepWaterDepth = TheAI->getAiData()->m_deepWaterDepth;
			xfer->xferReal(&deepWaterDepth);
		}
		xferRetailBlocks(xfer, TRUE);
	}

}

//-----------------------------------------------------------------------------
void Pathfinder::xfer( Xfer *xfer )
{

	// version
	const XferVersion currentVersion = 9;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	if (version >= 2)
	{
		for (ObjectID& id : m_queuedPathfindRequests)
			xfer->xferObjectID(&id);
		xfer->xferInt(&m_queuePRHead);
		xfer->xferInt(&m_queuePRTail);
		if (m_queuePRHead < 0 || m_queuePRHead >= PATHFIND_QUEUE_LEN ||
			m_queuePRTail < 0 || m_queuePRTail >= PATHFIND_QUEUE_LEN)
			throw XFER_INVALID_PARAMETERS;
		xfer->xferInt(&m_cumulativeCellsAllocated);
		UnsignedInt zoneUpdateFrame = m_zoneManager.getZoneUpdateFrame();
		xfer->xferUnsignedInt(&zoneUpdateFrame);

		struct Reservation
		{
			Int layer;
			ICoord2D position;
			ObjectID positionOwner;
			ObjectID goalOwner;
			ObjectID aircraftGoalOwner;
		};
		const Bool loading = xfer->getXferMode() == XFER_LOAD;
		auto findCell = [&](Int layer, Int x, Int y) -> PathfindCell* {
			if (layer == LAYER_GROUND)
				return getCell(LAYER_GROUND, x, y);
			return m_layers[layer].getCell(x, y);
		};
		std::vector<Reservation> reservations;
		for (Int layer = LAYER_GROUND; m_map && layer <= LAYER_LAST; ++layer)
		{
			if (layer != LAYER_GROUND && m_layers[layer].isUnused())
				continue;
			for (Int x = m_extent.lo.x; x <= m_extent.hi.x; ++x)
			{
				for (Int y = m_extent.lo.y; y <= m_extent.hi.y; ++y)
				{
					PathfindCell* cell = findCell(layer, x, y);
					if (!cell || !cell->hasInfo())
						continue;
					const Reservation entry{layer, {x, y}, cell->getPosUnit(), cell->getGoalUnit(), cell->getGoalAircraft()};
					if (entry.positionOwner == INVALID_ID && entry.goalOwner == INVALID_ID && entry.aircraftGoalOwner == INVALID_ID)
						continue;
					if (!loading)
						reservations.push_back(entry);
					else
					{
						if (entry.positionOwner != INVALID_ID)
							cell->setPosUnit(INVALID_ID, entry.position);
						if (entry.goalOwner != INVALID_ID)
							cell->setGoalUnit(INVALID_ID, entry.position);
						if (entry.aircraftGoalOwner != INVALID_ID)
							cell->setGoalAircraft(INVALID_ID, entry.position);
					}
				}
			}
		}
		UnsignedInt count = static_cast<UnsignedInt>(reservations.size());
		xfer->xferUnsignedInt(&count);
		for (UnsignedInt i = 0; i < count; ++i)
		{
			Reservation entry{};
			if (!loading)
				entry = reservations[i];
			xfer->xferInt(&entry.layer);
			xfer->xferICoord2D(&entry.position);
			xfer->xferObjectID(&entry.positionOwner);
			xfer->xferObjectID(&entry.goalOwner);
			xfer->xferObjectID(&entry.aircraftGoalOwner);
			if (!m_map || entry.layer < LAYER_GROUND || entry.layer > LAYER_LAST)
				throw XFER_INVALID_PARAMETERS;
			PathfindCell* cell = findCell(entry.layer, entry.position.x, entry.position.y);
			if (!cell)
				throw XFER_INVALID_PARAMETERS;
			if (loading)
			{
				if (entry.positionOwner != INVALID_ID)
					cell->setPosUnit(entry.positionOwner, entry.position);
				if (entry.goalOwner != INVALID_ID)
					cell->setGoalUnit(entry.goalOwner, entry.position);
				if (entry.aircraftGoalOwner != INVALID_ID)
					cell->setGoalAircraft(entry.aircraftGoalOwner, entry.position);
			}
			if (version >= 3 && entry.goalOwner != INVALID_ID)
				cell->xferSharedGoalUnits(xfer);
		}
		m_hasLoadedReservations = loading;
		if (loading)
			m_savedZoneUpdateFrame = zoneUpdateFrame;
	}
	if (version >= 4)
		xfer->xferUnsignedInt(&m_retailRouteRevision);
	if (version >= 5)
	{
		Bool hasZones = m_isMapReady;
		xfer->xferBool(&hasZones);
		if (hasZones)
		{
			if (!m_isMapReady)
				throw XFER_INVALID_PARAMETERS;
			m_zoneManager.xferConnectivity(xfer, m_map, m_layers, m_extent);
			if (version < 8 && xfer->getXferMode() == XFER_LOAD)
			{
				m_zoneManager.calculateZones(m_map, m_layers, m_extent);
				m_savedZoneUpdateFrame = m_zoneManager.getZoneUpdateFrame();
			}
		}
	}
	if (version >= 6)
		xfer->xferIRegion2D(&m_logicalExtent);
	else if (xfer->getXferMode() == XFER_LOAD && m_isMapReady)
		m_logicalExtent = currentLogicalPathfindExtent();
	xferRetailBlocks(xfer, version >= 9);
}

void Pathfinder::setHumanImpassable(const PolygonTrigger& area, Bool blocked)
{
	if (!m_map || area.getNumPoints() < 3)
		return;
	const IRegion2D& bounds = area.getBounds();
	const Int minX = std::max<Int>(m_extent.lo.x, REAL_TO_INT_FLOOR(bounds.lo.x / PATHFIND_CELL_SIZE_F));
	const Int maxX = std::min<Int>(m_extent.hi.x, REAL_TO_INT_FLOOR(bounds.hi.x / PATHFIND_CELL_SIZE_F));
	const Int minY = std::max<Int>(m_extent.lo.y, REAL_TO_INT_FLOOR(bounds.lo.y / PATHFIND_CELL_SIZE_F));
	const Int maxY = std::min<Int>(m_extent.hi.y, REAL_TO_INT_FLOOR(bounds.hi.y / PATHFIND_CELL_SIZE_F));
	const Int cellSize = PATHFIND_CELL_SIZE;
	Bool changed = FALSE;
	for (Int x = minX; x <= maxX; ++x)
	{
		for (Int y = minY; y <= maxY; ++y)
		{
			PathfindCell& cell = m_map[x][y];
			if (cell.isHumanImpassable() == blocked)
				continue;
			ICoord3D center{x * cellSize + cellSize / 2, y * cellSize + cellSize / 2, 0};
			if (!area.pointInTrigger(center))
				continue;
			if (blocked)
				m_humanImpassableCells.emplace(x, y);
			else
				m_humanImpassableCells.erase({x, y});
			cell.setHumanImpassable(blocked);
			changed = TRUE;
		}
	}
	if (changed)
		++m_retailRouteRevision;
}

void Pathfinder::clearHumanImpassable()
{
	if (m_map)
		for (const auto& [x, y] : m_humanImpassableCells)
			m_map[x][y].setHumanImpassable(FALSE);
	m_humanImpassableCells.clear();
}

void Pathfinder::xferHumanImpassable(Xfer* xfer)
{
	UnsignedInt size = static_cast<UnsignedInt>(m_humanImpassableCells.size());
	xfer->xferUnsignedInt(&size);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		clearHumanImpassable();
		for (UnsignedInt i = 0; i < size; ++i)
		{
			ICoord2D point;
			xfer->xferICoord2D(&point);
			PathfindCell* cell = m_map ? getCell(LAYER_GROUND, point.x, point.y) : nullptr;
			if (!cell || !m_humanImpassableCells.emplace(point.x, point.y).second)
				throw XFER_INVALID_PARAMETERS;
			cell->setHumanImpassable(TRUE);
		}
		return;
	}
	for (const auto& [x, y] : m_humanImpassableCells)
	{
		ICoord2D point{x, y};
		xfer->xferICoord2D(&point);
	}
}

void Pathfinder::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const RetailSaveBlocks::Block<Xfer> ignoredObstacle{
		"ignored-obstacle", [this](Xfer* x) { x->xferObjectID(&m_ignoreObstacleID); },
		[this] { m_ignoreObstacleID = INVALID_ID; }
	};
	const RetailSaveBlocks::Block<Xfer> humanImpassable{
		"human-impassable", [this](Xfer* x) { xferHumanImpassable(x); }, [this] { clearHumanImpassable(); }
	};
	if (xfer->getXferMode() == XFER_CRC && !m_zoneManager.hasDeepWater())
	{
		RetailSaveBlocks::transferSection(xfer, false, present, {ignoredObstacle, humanImpassable});
		return;
	}
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		ignoredObstacle,
		humanImpassable,
		{ "deep-water-zones",
			[this](Xfer* x)
			{
				const Bool mapHasZones = m_isMapReady && m_zoneManager.hasZones();
				Bool hasZones = mapHasZones;
				x->xferBool(&hasZones);
				if (hasZones != mapHasZones)
					throw XFER_INVALID_PARAMETERS;
				if (hasZones)
				{
					m_zoneManager.xferDeepWaterConnectivity(x);
					if (x->getXferMode() == XFER_LOAD && !m_zoneManager.hasDeepWater())
						m_zoneManager.initializeDryWaterConnectivity();
				}
			},
			[this]
			{
				if (!m_isMapReady)
					return;
				if (m_zoneManager.hasDeepWater())
					m_zoneManager.calculateZones(m_map, m_layers, m_extent);
				else
					m_zoneManager.initializeDryWaterConnectivity();
			} }
	});
}

//-----------------------------------------------------------------------------
void Pathfinder::loadPostProcess()
{
	if (m_hasLoadedReservations)
		m_zoneManager.setZoneUpdateFrame(m_savedZoneUpdateFrame);
}

struct NearTargetReachStruct
{
	const Object* obj;
	const LocomotorSet* locomotorSet;
	PathfindLayerEnum layer;
	Bool isCrusher;
	Bool beforeFirstUsableCell;
	Bool reached;
};

Int Pathfinder::nearTargetReachableCallback(Pathfinder* pathfinder, PathfindCell* from, PathfindCell* to, Int to_x, Int to_y, void* userData)
{
	NearTargetReachStruct* d = static_cast<NearTargetReachStruct*>(userData);
	if (to == nullptr || !pathfinder->validMovementPosition(d->isCrusher, d->locomotorSet->getValidSurfaces(), to))
		return d->beforeFirstUsableCell ? 0 : 1;
	d->beforeFirstUsableCell = FALSE;
	Coord3D cellCenter;
	pathfinder->adjustCoordToCell(to_x, to_y, TRUE, cellCenter, d->layer);
	if (!pathfinder->clientSafeQuickDoesPathExist(*d->locomotorSet, d->obj->getPosition(), &cellCenter, d->obj))
		return 0;
	d->reached = TRUE;
	return 1;
}

Bool Pathfinder::isNearTargetReachable(const Object* obj, const LocomotorSet& locomotorSet, const Coord3D& target, Real radius)
{
	if (obj == nullptr || obj->getAI() == nullptr)
		return FALSE;
	const PathfindLayerEnum layer = TheTerrainLogic->getLayerForDestination(&target);
	for (Int i = -1; i <= 1; ++i)
	{
		for (Int j = -1; j <= 1; ++j)
		{
			if (i == 0 && j == 0)
				continue;
			Coord3D start = target;
			start.x += i * radius;
			start.y += j * radius;
			NearTargetReachStruct info;
			info.obj = obj;
			info.locomotorSet = &locomotorSet;
			info.layer = layer;
			info.isCrusher = obj->getCrusherLevel() > 0;
			info.beforeFirstUsableCell = TRUE;
			info.reached = FALSE;
			iterateCellsAlongLine(start, target, layer, nearTargetReachableCallback, &info);
			if (info.reached)
				return TRUE;
		}
	}
	return FALSE;
}
