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

// PolygonTrigger.cpp
// Class to encapsulate polygon trigger areas.
// Author: John Ahlquist, November 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/DataChunk.h"
#include "Common/Errors.h"
#include "Common/MapObject.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/Xfer.h"
#include "GameLogic/CastleTemplateStore.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include <set>

/* ********* PolygonTrigger class ****************************/
PolygonTrigger *PolygonTrigger::ThePolygonTriggerListPtr = nullptr;
namespace
{
Int allocateTriggerID()
{
	return TheTerrainLogic ? TheTerrainLogic->allocatePolygonTriggerID() : 1;
}

void raiseTriggerID(Int id)
{
	if (TheTerrainLogic)
		TheTerrainLogic->raisePolygonTriggerID(id);
}

void setNextTriggerID(Int id)
{
	if (TheTerrainLogic)
		TheTerrainLogic->setNextPolygonTriggerID(id);
}
}
/**
 PolygonTrigger - Constructor.
*/
PolygonTrigger::PolygonTrigger(Int initialAllocation, Int mapID) :
m_nextPolygonTrigger(nullptr),
m_points(nullptr),
m_numPoints(0),
m_sizePoints(0),
m_exportWithScripts(false),
m_isWaterArea(false),
m_shouldRender(true),
m_selected(false),
m_isRiver(FALSE),
m_riverStart(0)
{
	if (initialAllocation < 2) initialAllocation = 2;
	m_points = NEW ICoord3D[initialAllocation];		// pool[]ify
	m_sizePoints = initialAllocation;
	m_triggerID = mapID < 0 ? allocateTriggerID() : mapID;

	m_waterHandle.m_polygon = this;

}


/**
 PolygonTrigger - Destructor - note - if linked, deletes linked items.
*/
PolygonTrigger::~PolygonTrigger()
{
	delete [] m_points;
	m_points = nullptr;

	if (m_nextPolygonTrigger) {
		PolygonTrigger *cur = m_nextPolygonTrigger;
		PolygonTrigger *next;
		while (cur) {
			next = cur->getNext();
			cur->setNextPoly(nullptr); // prevents recursion.
			deleteInstance(cur);
			cur = next;
		}
	}
}


/**
 PolygonTrigger::reallocate - increases the size of the points list.
 NOTE: It is expected that this will only get called in the editor, as in the game
 the poly triggers don't change.
*/
void PolygonTrigger::reallocate()
{
	DEBUG_ASSERTCRASH(m_numPoints <= m_sizePoints, ("Invalid m_numPoints."));
	if (m_numPoints == m_sizePoints) {
		if (m_sizePoints > INT_MAX / 2) {
			DEBUG_CRASH(("Too many points to allocate."));
			return;
		}
		// Reallocate.
		m_sizePoints += m_sizePoints;
		ICoord3D *newPts = NEW ICoord3D[m_sizePoints];
		Int i;
		for (i=0; i<m_numPoints; i++) {
			newPts[i] = m_points[i];
		}
		delete [] m_points;
		m_points = newPts;
	}
}

/**
* Find the polygon trigger with the matching ID
*/
PolygonTrigger *PolygonTrigger::getPolygonTriggerByID(Int triggerID)
{

	for( PolygonTrigger *poly = PolygonTrigger::getFirstPolygonTrigger();
			 poly; poly = poly->getNext() )
		if( poly->getID() == triggerID )
			return poly;

	// not found
	return nullptr;

}

/**
* PolygonTrigger::ParsePolygonTriggersDataChunk - read a polygon triggers chunk.
* Format is the newer CHUNKY format.
*	See PolygonTrigger::WritePolygonTriggersDataChunk for the writer.
*	Input: DataChunkInput
*
*/
Bool PolygonTrigger::ParsePolygonTriggersDataChunk(DataChunkInput &file, DataChunkInfo *info, void *userData)
{
	Int count;
	Int numPoints;
	Int triggerID;
	Int maxTriggerId = 0;
	Bool isWater;
	Bool isRiver;
	Int riverStart;
	AsciiString triggerName;
	AsciiString layerName;
	// Remove any existing polygon triggers, if any.
	PolygonTrigger::deleteTriggers(); // just in case.
	PolygonTrigger *pPrevTrig = nullptr;
	ICoord3D loc;
	count = file.readInt();
	while (count>0) {
		count--;
		triggerName = file.readAsciiString();
		if (info->version >= K_TRIGGERS_VERSION_4) {
			layerName = file.readAsciiString();
		}
		triggerID = file.readInt();
		isWater = false;
		if (info->version >= K_TRIGGERS_VERSION_2) {
			isWater = file.readByte();
		}
		isRiver = false;
		riverStart = 0;
		if (info->version >= K_TRIGGERS_VERSION_3) {
			isRiver = file.readByte();
			riverStart = file.readInt();
		}

		numPoints = file.readInt();
		PolygonTrigger *pTrig = newInstance(PolygonTrigger)(numPoints+1);
		pTrig->setTriggerName(triggerName);
		if (info->version >= K_TRIGGERS_VERSION_4) {
			pTrig->setLayerName(layerName);
		}
		pTrig->setWaterArea(isWater);
		pTrig->setRiver(isRiver);
		pTrig->setRiverStart(riverStart);
		pTrig->m_triggerID = triggerID;
		if (triggerID > maxTriggerId) {
			maxTriggerId = triggerID;
		}
		Int i;
		for (i=0; i<numPoints; i++) {
			loc.x = file.readInt();
			loc.y = file.readInt();
			loc.z = file.readInt();
			pTrig->addPoint(loc);
		}
#if !(RTS_GENERALS && RETAIL_COMPATIBLE_CRC)
		if (numPoints<2) {
			DEBUG_LOG(("Deleting polygon trigger '%s' with %d points.",
					pTrig->getTriggerName().str(), numPoints));
			deleteInstance(pTrig);
			continue;
		}
#endif
		if (pPrevTrig) {
			pPrevTrig->setNextPoly(pTrig);
		} else {
			PolygonTrigger::addPolygonTrigger(pTrig);
		}
		pPrevTrig = pTrig;
	}
	if (info->version == K_TRIGGERS_VERSION_1)
	{
		// before water areas existed, so create a default one.
		PolygonTrigger *pTrig = newInstance(PolygonTrigger)(4);
		pTrig->setWaterArea(true);
#ifdef RTS_DEBUG
		pTrig->setTriggerName("AutoAddedWaterAreaTrigger");
#endif
		pTrig->m_triggerID = maxTriggerId++;
		loc.x = -30*MAP_XY_FACTOR;
		loc.y = -30*MAP_XY_FACTOR;
		loc.z = 7;  // The old water position.
		pTrig->addPoint(loc);
		loc.x = 30*MAP_XY_FACTOR + TheGlobalData->m_waterExtentX;
		pTrig->addPoint(loc);
		loc.y = 30*MAP_XY_FACTOR + TheGlobalData->m_waterExtentY;
		pTrig->addPoint(loc);
		loc.x = -30*MAP_XY_FACTOR;
		pTrig->addPoint(loc);
		if (pPrevTrig) {
			pPrevTrig->setNextPoly(pTrig);
		} else {
			PolygonTrigger::addPolygonTrigger(pTrig);
		}
		pPrevTrig = pTrig;
	}
	setNextTriggerID(maxTriggerId+1);
	DEBUG_ASSERTCRASH(file.atEndOfChunk(), ("Incorrect data file length."));
	return true;
}

/**
* PolygonTrigger::WritePolygonTriggersDataChunk - Writes a Polygon triggers chunk.
* Format is the newer CHUNKY format.
*	See PolygonTrigger::ParsePolygonTriggersDataChunk for the reader.
*	Input: DataChunkInput
*
*/
void PolygonTrigger::WritePolygonTriggersDataChunk(DataChunkOutput &chunkWriter)
{
#if RTS_GENERALS && RETAIL_COMPATIBLE_DATA
	const DataChunkVersionType version = K_TRIGGERS_VERSION_3;
#else
	const DataChunkVersionType version = K_TRIGGERS_VERSION_4;
#endif
	chunkWriter.openDataChunk("PolygonTriggers", version);

		PolygonTrigger *pTrig;
		Int count = 0;
		for (pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext()) {
			count++;
		}
		chunkWriter.writeInt(count);
		for (pTrig=PolygonTrigger::getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext()) {
			chunkWriter.writeAsciiString(pTrig->getTriggerName());
			if (version >= K_TRIGGERS_VERSION_4) {
				chunkWriter.writeAsciiString(pTrig->getLayerName());
			}
			chunkWriter.writeInt(pTrig->getID());
			chunkWriter.writeByte(pTrig->isWaterArea());
			chunkWriter.writeByte(pTrig->isRiver());
			chunkWriter.writeInt(pTrig->getRiverStart());
			chunkWriter.writeInt(pTrig->getNumPoints());
			Int i;
			for (i=0; i<pTrig->getNumPoints(); i++) {
				ICoord3D loc = *pTrig->getPoint(i);
				chunkWriter.writeInt( loc.x);
				chunkWriter.writeInt( loc.y);
				chunkWriter.writeInt( loc.z);
			}
		}

	chunkWriter.closeDataChunk();
}

/**
 PolygonTrigger::updateBounds - Updates the bounds.
*/
void PolygonTrigger::updateBounds()	const
{
	const Int BIG_INT=0x7ffff0;
	m_bounds.lo.x = m_bounds.lo.y = BIG_INT;
	m_bounds.hi.x = m_bounds.hi.y = -BIG_INT;
	Int i;
	for (i=0; i<m_numPoints; i++) {
		m_bounds.uniteWith(m_points[i].asICoord2D());
	}
	m_boundsNeedsUpdate = 0;
	Real halfWidth = (m_bounds.hi.x - m_bounds.lo.x) / 2.0f;
	Real halfHeight = (m_bounds.hi.y + (isCastleArea() ? -m_bounds.lo.y : m_bounds.lo.y)) / 2.0f;

	m_radius = WWMath::SqrtOrigin(halfHeight*halfHeight + halfWidth*halfWidth);
}

const IRegion2D& PolygonTrigger::getBounds() const
{
	if (m_boundsNeedsUpdate)
		updateBounds();
	return m_bounds;
}


/**
 PolygonTrigger::addPolygonTrigger adds a trigger to the list of triggers.
*/
void PolygonTrigger::addPolygonTrigger(PolygonTrigger *pTrigger)
{
	for (PolygonTrigger *pTrig=getFirstPolygonTrigger(); pTrig; pTrig = pTrig->getNext()) {
		DEBUG_ASSERTCRASH(pTrig != pTrigger, ("Attempting to add trigger already in list."));
		if (pTrig==pTrigger) return;
	}
	pTrigger->m_nextPolygonTrigger = ThePolygonTriggerListPtr;
	ThePolygonTriggerListPtr = pTrigger;
	if (pTrigger->m_standingWater || pTrigger->isCastleArea())
		raiseTriggerID(pTrigger->m_triggerID);
}

PolygonTrigger* PolygonTrigger::findByName(const AsciiString& name, Bool includeRetired)
{
	for (auto* polygon = getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
		if ((includeRetired || !polygon->isRetired()) && polygon->getTriggerName() == name)
			return polygon;
	return nullptr;
}

void PolygonTrigger::setTransitionCallback(TransitionCallback callback, void* userData)
{
	m_transitionCallback = callback;
	m_transitionUserData = userData;
}

void PolygonTrigger::clearTransitionCallback()
{
	m_transitionCallback = nullptr;
	m_transitionUserData = nullptr;
}

void PolygonTrigger::notifyObjectEntered(Object* object) const
{
	if (m_transitionCallback)
		m_transitionCallback(object, m_transitionUserData, TRUE);
}

void PolygonTrigger::notifyObjectExited(Object* object) const
{
	if (m_transitionCallback)
		m_transitionCallback(object, m_transitionUserData, FALSE);
}

void PolygonTrigger::retireCastleAreas(ObjectID owner)
{
	Bool changed = FALSE;
	for (auto* polygon = getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
	{
		if (polygon->m_castleAreaOwner == owner)
		{
			polygon->clearTransitionCallback();
			polygon->m_castleAreaOwner = INVALID_ID;
			AsciiString retired;
			retired.format("%s (retired %d)", polygon->getTriggerName().str(), polygon->getID());
			polygon->setTriggerName(retired);
			changed = TRUE;
		}
	}
	if (changed)
		refreshObjectMembership();
}

void PolygonTrigger::refreshObjectMembership()
{
	for (Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
		if (!object->isDestroyed())
			object->setTriggerAreaFlagsForChangeInPosition(TRUE);
}

void PolygonTrigger::xferCastleAreas(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	std::vector<PolygonTrigger*> areas;
	if (!loading)
	{
		for (auto* polygon = getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
			if (polygon->isCastleArea())
				areas.push_back(polygon);
		if (areas.empty() && xfer->getXferMode() == XFER_CRC)
			return;
	}

	RetailSaveBlocks::transferSection(xfer, loading, present,
	{
		{ "castle-perimeter-areas", [&](Xfer* x)
		{
			UnsignedInt count = static_cast<UnsignedInt>(areas.size());
			x->xferUnsignedInt(&count);
			if (count > CastleTemplates::MAX_BODY_SIZE / sizeof(ICoord3D))
				throw ERROR_CORRUPT_FILE_FORMAT;
			for (UnsignedInt i = 0; i < count; ++i)
			{
				PolygonTrigger* polygon = loading ? nullptr : areas[count - 1 - i];
				Int id = polygon ? polygon->getID() : 0;
				ObjectID owner = polygon ? *polygon->m_castleAreaOwner : INVALID_ID;
				AsciiString name = polygon ? polygon->getTriggerName() : AsciiString::TheEmptyString;
				Int points = polygon ? polygon->getNumPoints() : 0;
				x->xferInt(&id);
				x->xferObjectID(&owner);
				x->xferAsciiString(&name);
				x->xferInt(&points);
				if (loading)
				{
					if (id <= 0 || id == INT_MAX || getPolygonTriggerByID(id) ||
						points < 3 || static_cast<std::size_t>(points) > CastleTemplates::MAX_BODY_SIZE / sizeof(ICoord3D))
						throw ERROR_CORRUPT_FILE_FORMAT;
					polygon = newInstance(PolygonTrigger)(points, id);
					polygon->setTriggerName(name);
					polygon->setCastleAreaOwner(owner);
					addPolygonTrigger(polygon);
				}
				for (Int j = 0; j < points; ++j)
				{
					ICoord3D point = loading ? ICoord3D{} : *polygon->getPoint(j);
					x->xferICoord3D(&point);
					if (loading)
						polygon->addPoint(point);
				}
			}
		}, {} }
	});
}

void PolygonTrigger::setStandingWater(StandingWaterSettings settings)
{
	m_standingWater = std::make_unique<StandingWaterSettings>(std::move(settings));
	setWaterArea(true);
}

void PolygonTrigger::setBfmeTriggerAreaId(UnsignedInt id)
{
	m_bfmeTriggerAreaId = id;
	m_boundsNeedsUpdate = true;
}

void PolygonTrigger::setImportedRiverBanks(std::vector<Coord2D> banks)
{
	m_importedRiverBanks = std::move(banks);
	m_importedRiverBounds = {m_importedRiverBanks.front(), m_importedRiverBanks.front()};
	for (const Coord2D &bank : m_importedRiverBanks)
		m_importedRiverBounds.uniteWith(bank);
	m_authoredRiverHeight = m_points[0].z;
	setWaterArea(TRUE);
	setRiver(TRUE);
}

void PolygonTrigger::setImportedRiverHeight(Int height)
{
	for (Int i = 0; i < m_numPoints; ++i)
		m_points[i].z = height;
}

Bool PolygonTrigger::pointInImportedRiver(Real x, Real y) const
{
	if (!m_importedRiverBounds.contains(x, y))
		return FALSE;

	Bool inside = FALSE;
	const Coord2D *previous = &m_importedRiverBanks.back();
	for (const Coord2D &current : m_importedRiverBanks)
	{
		const Coord2D *low = previous;
		const Coord2D *high = &current;
		previous = &current;
		if (low->y > high->y)
			std::swap(low, high);
		if (y <= low->y || y > high->y || x > std::max(low->x, high->x))
			continue;

		const Real ray = (x - low->x) * (high->y - low->y);
		const Real edge = (y - low->y) * (high->x - low->x);
		if (ray <= edge)
			inside = !inside;
	}
	return inside;
}

void PolygonTrigger::assignImportedIDs(const std::vector<PolygonTrigger *> &polygons,
	const std::vector<PolygonTrigger *> &rivers)
{
	std::set<Int> used;
	for (const PolygonTrigger *polygon = getFirstPolygonTrigger(); polygon; polygon = polygon->getNext())
		used.insert(polygon->getID());
	const auto assignGroup = [&used](const std::vector<PolygonTrigger *> &group)
	{
		std::set<Int> reserved = used;
		for (const PolygonTrigger *polygon : group)
			reserved.insert(polygon->getID());

		Int next = 1;
		for (PolygonTrigger *polygon : group)
		{
			if (used.insert(polygon->getID()).second)
				continue;
			while (reserved.count(next))
				++next;
			polygon->m_triggerID = next++;
			used.insert(polygon->m_triggerID);
		}
	};
	assignGroup(polygons);
	assignGroup(rivers);
}

void PolygonTrigger::installImportedPolygons(const std::vector<PolygonTrigger *> &polygons)
{
	for (auto it = polygons.rbegin(); it != polygons.rend(); ++it)
	{
		PolygonTrigger *polygon = *it;
		polygon->m_nextPolygonTrigger = ThePolygonTriggerListPtr;
		ThePolygonTriggerListPtr = polygon;
		raiseTriggerID(polygon->getID());
	}
}

/**
 PolygonTrigger::removePolygonTrigger removes a trigger to the list of
	triggers.  note - does NOT delete pTrigger.
*/
void PolygonTrigger::removePolygonTrigger(PolygonTrigger *pTrigger)
{
	PolygonTrigger *pPrev = nullptr;
	PolygonTrigger *pTrig=getFirstPolygonTrigger();
	for (; pTrig; pTrig = pTrig->getNext()) {
		if (pTrig==pTrigger) break;
		pPrev = pTrig;
	}
	DEBUG_ASSERTCRASH(pTrig, ("Attempting to remove a polygon not in the list."));
	if (pTrig) {
		if (pPrev) {
			DEBUG_ASSERTCRASH(pTrigger==pPrev->m_nextPolygonTrigger, ("Logic error.  jba."));
			pPrev->m_nextPolygonTrigger = pTrig->m_nextPolygonTrigger;
		} else {
			DEBUG_ASSERTCRASH(pTrigger==ThePolygonTriggerListPtr, ("Logic error.  jba."));
			ThePolygonTriggerListPtr = pTrig->m_nextPolygonTrigger;
		}
	}
	pTrigger->m_nextPolygonTrigger = nullptr;
}

/**
 PolygonTrigger::deleteTriggers Deletes list of triggers.
*/
void PolygonTrigger::deleteTriggers()
{
	PolygonTrigger *pList = ThePolygonTriggerListPtr;
	ThePolygonTriggerListPtr = nullptr;
	setNextTriggerID(1);
	deleteInstance(pList);
}

/**
 PolygonTrigger::addPoint adds a point at the end of the polygon.
 NOTE: It is expected that this will only get called in the editor, as in the game
 the poly triggers don't change.
*/
void PolygonTrigger::addPoint(const ICoord3D &point)
{
	DEBUG_ASSERTCRASH(m_numPoints <= m_sizePoints, ("Invalid m_numPoints."));
	if (m_numPoints == m_sizePoints) {
		reallocate();
	}
	m_points[m_numPoints] = point;
	m_numPoints++;
	m_boundsNeedsUpdate = true;
}

/**
 PolygonTrigger::setPoint sets the point at index ndx.
 NOTE: It is expected that this will only get called in the editor, as in the game
 the poly triggers don't change.
*/
void PolygonTrigger::setPoint(const ICoord3D &point, Int ndx)
{
	DEBUG_ASSERTCRASH(ndx>=0 && ndx <= m_numPoints, ("Invalid ndx."));
	if (ndx<0) return;
	if (ndx == m_numPoints) {
		// we are setting first available unused point
		addPoint(point);
		return;
	}
	if (ndx>m_numPoints) {
		// Can't skip points.
		return;
	}
	m_points[ndx] = point;
	m_boundsNeedsUpdate = true;
}

/**
 PolygonTrigger::insertPoint .
 NOTE: It is expected that this will only get called in the editor, as in the game
 the poly triggers don't change.
*/
void PolygonTrigger::insertPoint(const ICoord3D &point, Int ndx)
{
	DEBUG_ASSERTCRASH(ndx>=0 && ndx <= m_numPoints, ("Invalid ndx."));
	if (ndx<0) return;
	if (ndx == m_numPoints) {
		// we are setting first available unused point
		addPoint(point);
		return;
	}
	if (m_numPoints == m_sizePoints) {
		reallocate();
	}
	Int i;
	for (i=m_numPoints; i>ndx; i--) {
		m_points[i] = m_points[i-1];
	}
	m_points[ndx] = point;
	m_numPoints++;
	m_boundsNeedsUpdate = true;
}

/**
 PolygonTrigger::deletePoint .
 NOTE: It is expected that this will only get called in the editor, as in the game
 the poly triggers don't change.
*/
void PolygonTrigger::deletePoint(Int ndx)
{
	DEBUG_ASSERTCRASH(ndx>=0 && ndx < m_numPoints, ("Invalid ndx."));
	if (ndx<0 || ndx>=m_numPoints) return;
	Int i;
	for (i=ndx; i<m_numPoints-1; i++) {
		m_points[i] = m_points[i+1];
	}
	m_numPoints--;
	m_boundsNeedsUpdate = true;
}

void PolygonTrigger::getCenterPoint(Coord3D* pOutCoord)	const
{
	DEBUG_ASSERTCRASH(pOutCoord != nullptr, ("pOutCoord was null. Non-Fatal, but shouldn't happen."));
	if (!pOutCoord) {
		return;
	}

	if (m_boundsNeedsUpdate) {
		updateBounds();
	}
	(*pOutCoord).x = (m_bounds.lo.x + m_bounds.hi.x) / 2.0f;
	(*pOutCoord).y = (m_bounds.lo.y + m_bounds.hi.y) / 2.0f;

	(*pOutCoord).z = TheTerrainLogic->getGroundHeight(pOutCoord->x, pOutCoord->y);
}

Real PolygonTrigger::getRadius()	const
{
	if (m_boundsNeedsUpdate) {
		updateBounds();
	}
	return m_radius;
}


/**
 PolygonTrigger - pointInTrigger.
*/
Bool PolygonTrigger::pointInTrigger(const Coord3D &point) const
{
	if (m_boundsNeedsUpdate)
		updateBounds();
	const auto canReachBounds = [](Real value, Int lo, Int hi) {
		return value > static_cast<double>(lo) - 1.0 && value < static_cast<double>(hi) + 1.0;
	};
	if (!canReachBounds(point.x, m_bounds.lo.x, m_bounds.hi.x) ||
		!canReachBounds(point.y, m_bounds.lo.y, m_bounds.hi.y))
		return FALSE;
	ICoord3D ground = {static_cast<Int>(point.x), static_cast<Int>(point.y), 0};
	return pointInTrigger(ground);
}

Bool PolygonTrigger::pointInTrigger(ICoord3D &point) const
{
	if (isRetired())
		return FALSE;
	if (m_boundsNeedsUpdate) {
		updateBounds();
	}
	if (point.x < m_bounds.lo.x) return false;
	if (point.y < m_bounds.lo.y) return false;
	if (point.x > m_bounds.hi.x) return false;
	if (point.y > m_bounds.hi.y) return false;

	Bool inside = false;
	Int i;
	for (i=0; i<m_numPoints; i++) {
		ICoord3D pt1 = m_points[i];
		ICoord3D pt2;
		if (i==m_numPoints-1) {
			pt2 = m_points[0];
		} else {
			pt2 = m_points[i+1];
		}
		if (pt1.y == pt2.y) {
			continue; // ignore horizontal lines.
		}
		if (pt1.y < point.y && pt2.y < point.y) continue;
		if (pt1.y >= point.y && pt2.y >= point.y) continue;
		if (pt1.x<point.x && pt2.x < point.x) continue;
		// Line segment crosses ray from point x->infinity.
		Int dy = pt2.y-pt1.y;
		Int dx = pt2.x-pt1.x;

		const Real numerator = (m_standingWater || m_bfmeTriggerAreaId || isCastleArea() || m_isRiver) ? static_cast<Real>(Int64(dx) * (point.y - pt1.y))
			: static_cast<Real>(dx * (point.y - pt1.y));
		Real intersectionX = pt1.x + numerator / static_cast<Real>(dy);
		if (intersectionX >= point.x) {
			inside = !inside;
		}
	}
	return inside;
}

// ------------------------------------------------------------------------------------------------
const WaterHandle* PolygonTrigger::getWaterHandle()	const
{

	if( isWaterArea() )
		return &m_waterHandle;

	return nullptr;  // this polygon trigger is not a water area

}

Bool PolygonTrigger::isValid() const
{
	if (m_numPoints == 0) {
		return FALSE;
	}

	return TRUE;
}

// ------------------------------------------------------------------------------------------------
/** CRC */
// ------------------------------------------------------------------------------------------------
void PolygonTrigger::crc( Xfer *xfer )
{

}

// ------------------------------------------------------------------------------------------------
/** Xfer method
	* Version Info:
	* 1: Initial version */
// ------------------------------------------------------------------------------------------------
void PolygonTrigger::xfer( Xfer *xfer )
{

	// version
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	// number of data points
	xfer->xferInt( &m_numPoints );

	// xfer all data points
	ICoord3D *point;
	for( Int i = 0; i < m_numPoints; ++i )
	{

		// get this point
		point = &m_points[ i ];

		// xfer point
		xfer->xferICoord3D( point );

	}

	// bounds
	xfer->xferIRegion2D( &m_bounds );

	// radius
	xfer->xferReal( &m_radius );

	// bounds need update
	xfer->xferBool( &m_boundsNeedsUpdate );

}

// ------------------------------------------------------------------------------------------------
/** Load post process */
// ------------------------------------------------------------------------------------------------
void PolygonTrigger::loadPostProcess()
{

}
