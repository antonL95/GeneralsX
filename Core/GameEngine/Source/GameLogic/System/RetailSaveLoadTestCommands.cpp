#include "PreRTS.h"

#include <cstdio>
#include <string_view>

#include "Common/Player.h"
#include "Common/LatchRestore.h"
#include "Common/Team.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/PathfindCell.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/TerrainLogic.h"
#include "Common/GameEngine.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/PlayerTemplate.h"
#include "Common/RandomValue.h"
#include "GameClient/MapUtil.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/RetailEva.h"
#include "GameLogic/RetailTerrainFire.h"
#include "GameNetwork/GameInfo.h"
#include <cstring>
#include "GameClient/ControlBar.h"

namespace
{
void runRetailSaveLoadPartitionTestCommand(std::string_view action, Object* object, const char* argument, UnsignedInt frame)
{
	if (!object)
		return;

	const GeometryInfo& geometry = object->getGeometryInfo();
	if (action == "snapshot-partition-scale")
	{
		Real factor;
		if (std::sscanf(argument, "%f", &factor) == 1 && factor > 0.0f)
			object->setGeometryInfo(GeometryInfo(geometry.getGeomType(), FALSE, geometry.getMaxHeightAbovePosition() * factor,
				geometry.getMajorRadius() * factor, geometry.getMinorRadius() * factor));
		return;
	}

	const PartitionData* data = object->friend_getPartitionData();
	if (!data)
		return;

	Int count = 0;
	std::fprintf(stderr, "TEST save-load partition frame=%u template=%s major=%.2f cells=", frame,
		object->getTemplate()->getName().str(), geometry.getMajorRadius());
	for (Int y = 0; y < ThePartitionManager->getCellCountY(); ++y)
	{
		for (Int x = 0; x < ThePartitionManager->getCellCountX(); ++x)
		{
			for (auto* entry = ThePartitionManager->getCellAt(x, y)->getFirstCoiInCell(); entry; entry = entry->getNextCoi())
			{
				if (entry->getModule() != data)
					continue;
				std::fprintf(stderr, "%d,%d;", x, y);
				++count;
				break;
			}
		}
	}
	std::fprintf(stderr, " count=%d\n", count);
}

void runRetailSaveLoadWallTestCommand(std::string_view action, Player* player, Object* wall,
	const char* name, const Coord3D& position, UnsignedInt frame)
{
	if (action == "snapshot-wall-reinforce")
	{
		Waypoint* waypoint = TheTerrainLogic->getFirstWaypoint();
		Team* team = player ? player->getDefaultTeam() : nullptr;
		if (!waypoint || !team)
			return;
		auto* info = const_cast<TeamTemplateInfo*>(team->getPrototype()->getTemplateInfo());
		LatchRestore<Int> count(info->m_numUnitsInfo, 1);
		LatchRestore<TCreateUnitsInfo> entry(info->m_unitsInfo[0], {1, 1, "GondorCastleWallSegment"});
		LatchRestore<AsciiString> transport(info->m_transportUnitType, AsciiString());
		LatchRestore<AsciiString> origin(info->m_startReinforceWaypoint, AsciiString());
		LatchRestore<Coord3D> location(*const_cast<Coord3D*>(waypoint->getLocation()), position);
		ScriptAction* script = newInstance(ScriptAction)(ScriptAction::CREATE_REINFORCEMENT_TEAM);
		script->getParameter(0)->friend_setString(team->getName());
		script->getParameter(1)->friend_setString(waypoint->getName());
		TheScriptActions->executeAction(script);
		deleteInstance(script);
		return;
	}
	if (action == "snapshot-wall-occupant")
	{
		const Object* unit = TheScriptEngine->getUnitNamed(name);
		std::fprintf(stderr, "TEST save-load wall-occupant frame=%u name=%s layer=%d walkable=%d\n", frame, name,
			unit ? static_cast<Int>(unit->getLayer()) : -1,
			unit && TheAI->pathfinder()->isPointOnWall(unit->getPosition()));
		return;
	}
	if (!wall)
		return;
	if (action == "snapshot-wall-delete")
	{
		wall->setName(name);
		TheScriptEngine->addObjectToCache(wall);
		ScriptAction* script = newInstance(ScriptAction)(ScriptAction::NAMED_DELETE);
		script->getParameter(0)->friend_setString(wall->getName());
		TheScriptActions->executeAction(script);
		deleteInstance(script);
		return;
	}
	const ThingTemplate* type = TheThingFactory->findTemplate("GondorFighter", FALSE);
	if (!type || !TheAI->pathfinder()->isPointOnWall(wall->getPosition()))
		return;
	Object* unit = TheThingFactory->newObjectFromExactTemplate(type, wall->getTeam(), OBJECT_STATUS_MASK_NONE);
	Coord3D deck = *wall->getPosition();
	deck.z = TheTerrainLogic->getLayerHeight(deck.x, deck.y, LAYER_WALL);
	unit->setPosition(&deck);
	unit->setDestinationLayer(LAYER_WALL);
	unit->setLayer(LAYER_WALL);
	unit->setName(name);
	TheScriptEngine->addObjectToCache(unit);
}

void runRetailSaveLoadPathTestCommand(std::string_view action, Object* object, UnsignedInt frame)
{
	if (action == "snapshot-obstacle-count")
	{
		Int count = 0;
		if (object)
		{
			Pathfinder* pathfinder = TheAI->pathfinder();
			const ICoord2D& extent = *pathfinder->getExtent();
			for (Int y = 0; y <= extent.y; ++y)
				for (Int x = 0; x <= extent.x; ++x)
					if (const PathfindCell* cell = pathfinder->getCell(LAYER_GROUND, x, y);
						cell && cell->getType() == PathfindCell::CELL_OBSTACLE && cell->getObstacleID() == object->getID())
						++count;
		}
		std::fprintf(stderr, "TEST save-load obstacle-count frame=%u template=%s cells=%d\n", frame,
			object ? object->getTemplate()->getName().str() : "-", count);
		return;
	}
	if (action == "snapshot-obstacle-owner")
	{
		Bool ownsCell = FALSE;
		if (object)
		{
			const Coord3D& position = *object->getPosition();
			const PathfindCell* cell = TheAI->pathfinder()->getCell(LAYER_GROUND,
				REAL_TO_INT_FLOOR(position.x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(position.y / PATHFIND_CELL_SIZE_F));
			ownsCell = cell && cell->getType() == PathfindCell::CELL_OBSTACLE && cell->getObstacleID() == object->getID();
		}
		std::fprintf(stderr, "TEST save-load obstacle frame=%u template=%s ownsCell=%d\n", frame,
			object ? object->getTemplate()->getName().str() : "-", ownsCell);
		return;
	}
	if (action == "snapshot-register-footprint")
	{
		if (object)
			TheAI->pathfinder()->addObjectToPathfindMap(object);
		return;
	}
	if (action == "snapshot-wall-state")
	{
		const Bool walkable = object && TheAI->pathfinder()->isPointOnWall(object->getPosition());
		std::fprintf(stderr, "TEST save-load wall-state frame=%u template=%s walkable=%d\n", frame,
			object ? object->getTemplate()->getName().str() : "-", walkable);
		return;
	}
	AIUpdateInterface* ai = object ? object->getAIUpdateInterface() : nullptr;
	if (action == "snapshot-path-queue")
	{
		Bool queued = FALSE;
		if (ai)
		{
			Coord3D goal = *object->getPosition();
			goal.x += 80.0f;
			ai->requestPath(&goal, TRUE);
			if (ai->isWaitingForPath())
				queued = TheAI->pathfinder()->queueForPath(object->getID());
		}
		std::fprintf(stderr, "TEST save-load path-queue frame=%u queued=%d\n", frame, queued);
		return;
	}
	std::fprintf(stderr, "TEST save-load path-state frame=%u waiting=%d\n", frame,
		ai ? static_cast<Int>(ai->isWaitingForPath()) : -1);
}

void runRetailSaveLoadBookTestCommand(Player* player, const char* templateName)
{
	Object* book = player ? player->getRetailSpellBook() : nullptr;
	const ThingTemplate* type = TheThingFactory->findTemplate(templateName, FALSE);
	if (!book || !type)
	{
		std::fprintf(stderr, "TEST save-load spellbook repair fixture missing object or template\n");
		return;
	}
	const ObjectID bookID = book->getID();
	Object* unit = TheThingFactory->newObjectFromExactTemplate(type, player->getDefaultTeam(), OBJECT_STATUS_MASK_NONE);
	const ObjectID unitID = unit->getID();
	const Bool lookup = bookID != unitID && TheGameLogic->findObjectByID(bookID) == book &&
		TheGameLogic->findObjectByID(unitID) == unit;
	std::fprintf(stderr, "TEST save-load repaired spellbook id=%u unit=%u lookup=%d\n",
		static_cast<UnsignedInt>(bookID), static_cast<UnsignedInt>(unitID), lookup);
}
}

namespace
{
namespace MapIniReset
{
namespace
{
void probe(const RetailTestCommands::Context& ctx)
{
	const PlayerTemplate* player = ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY("FactionNeutral"));
	const ParticleSystemTemplate* particle = TheParticleSystemManager->findTemplate("FXSplash02");
	RetailTerrainFire fire;
	fire.initialize(1, 1, {1});
	std::fprintf(stderr, "TEST map-ini %s player=%u particle=%.1f fire=%d\n", ctx.argument,
		player ? player->getMoney()->countMoney() : 0, particle ? particle->getWindStrength() : -1.0f,
		fire.cellAt(5, 5).fuel);
	std::fprintf(stderr, "TEST map-ini extras %s player=%d particle=%d\n", ctx.argument,
		ThePlayerTemplateStore->findPlayerTemplate(NAMEKEY("MapIniResetPlayerFixture")) != nullptr,
		TheParticleSystemManager->findTemplate("MapIniResetParticleFixture") != nullptr);
}

void startNextMap(const RetailTestCommands::Context& ctx)
{
	const MapMetaData* next = TheMapCache->ensureRetailLaunchMap(ctx.argument);
	if (!next || !TheSkirmishGameInfo)
		return;

	if (TheGlobalData->m_mapName.compareNoCase(next->m_fileName) == 0)
	{
		std::fprintf(stderr, "TEST map-ini finished %s\n", next->m_fileName.str());
		TheGameEngine->setQuitting(TRUE);
		return;
	}

	std::fprintf(stderr, "TEST map-ini leaving %s\n", TheGlobalData->m_mapName.str());
	TheWritableGlobalData->m_initialFile.clear();
	TheGameLogic->exitGame();
	TheWritableGlobalData->m_pendingFile = next->m_fileName;
	TheSkirmishGameInfo->setMap(next->m_fileName);
	TheSkirmishGameInfo->setMapCRC(next->m_CRC);
	TheSkirmishGameInfo->setMapSize(next->m_filesize);
	GameMessage* start = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	start->appendIntegerArgument(GAME_SKIRMISH);
	start->appendIntegerArgument(DIFFICULTY_NORMAL);
	InitRandom(TheSkirmishGameInfo->getSeed());
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerAction("map-ini-probe", probe);
	registerAction("map-ini-eva-queue", [](const Context& ctx) {
		RetailEva::queue(ctx.player, "MapIniResetFixture");
	});
	registerAction("map-ini-eva-probe", [](const Context& ctx) {
		UnsignedInt frame = 0;
		std::fprintf(stderr, "TEST map-ini eva %s played=%d\n", ctx.argument,
			RetailEva::getLastPlayed("MapIniResetFixture", frame));
	});
	registerAction("map-ini-existing-queue", [](const Context& ctx) {
		RetailEva::queue(ctx.player, "BuildingCaptured");
	});
	registerAction("map-ini-existing-probe", [](const Context& ctx) {
		UnsignedInt frame = 0;
		std::fprintf(stderr, "TEST map-ini existing %s played=%d\n", ctx.argument,
			RetailEva::getLastPlayed("BuildingCaptured", frame));
	});
	registerAction("map-ini-next", startNextMap);
}
}

namespace ControlBarOverride
{


namespace
{
void setOverride(const RetailTestCommands::Context &ctx)
{
	const ThingTemplate *templ = TheThingFactory->findTemplate(ctx.targetName, FALSE);
	const Int slot = ctx.ordinal - 1;
	const Bool remove = std::strcmp(ctx.argument, "-") == 0;
	const CommandButton *button = remove ? nullptr : TheControlBar->findCommandButton(ctx.argument);
	const Bool valid = templ && slot >= 0 && slot < MAX_COMMANDS_PER_SET && (remove || button);
	if (valid)
		TheGameLogic->setControlBarOverride(templ->friend_getCommandSetString(), slot, button);
	ConstCommandButtonPtr found = nullptr;
	const Bool stored = valid && TheGameLogic->findControlBarOverride(templ->friend_getCommandSetString(), slot, found);
	std::fprintf(stderr, "TEST controlbar-override frame=%u type=%s slot=%d set=%d stored=%d button=%s\n",
		ctx.frame, ctx.targetName, ctx.ordinal, valid, stored, found ? found->getName().str() : "-");
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerAction("controlbar-override", setOverride);
}
}
}

namespace RetailTestCommands
{
void registerRetailSaveLoadTestCommands()
{
	const auto partition = [](const Context& ctx) {
		runRetailSaveLoadPartitionTestCommand(ctx.action, ctx.findObject(true), ctx.argument, ctx.frame);
	};
	registerAction("snapshot-partition-cells", partition);
	registerAction("snapshot-partition-scale", partition);

	const auto path = [](const Context& ctx) {
		runRetailSaveLoadPathTestCommand(ctx.action, ctx.findObject(true), ctx.frame);
	};
	registerAction("snapshot-path-state", path);
	registerAction("snapshot-path-queue", path);
	registerAction("snapshot-register-footprint", path);
	registerAction("snapshot-obstacle-owner", path);
	registerAction("snapshot-obstacle-count", path);
	registerAction("snapshot-wall-state", path);

	const auto wall = [](const Context& ctx) {
		const Coord3D position = ctx.hasPosition ? ctx.groundLocation() : Coord3D{};
		runRetailSaveLoadWallTestCommand(ctx.action, ctx.player, ctx.findObject(true), ctx.argument, position, ctx.frame);
	};
	registerAction("snapshot-wall-reinforce", wall);
	registerAction("snapshot-wall-occupy", wall);
	registerAction("snapshot-wall-occupant", wall);
	registerAction("snapshot-wall-delete", wall);

	registerAction("snapshot-book-repair", [](const Context& ctx) {
		runRetailSaveLoadBookTestCommand(ctx.player, ctx.targetName);
	});
	MapIniReset::registerActions();
	ControlBarOverride::registerActions();
	registerAction("match-footprints", [](const Context& ctx) {
		Pathfinder* pathfinder = TheAI->pathfinder();
		std::vector<const Object*> structures;
		for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || obj->isContained() || !obj->isKindOf(KINDOF_STRUCTURE))
				continue;
			if (obj->isKindOf(KINDOF_NO_COLLIDE) || obj->isKindOf(KINDOF_INERT) || obj->isKindOf(KINDOF_BRIDGE) ||
				obj->isKindOf(KINDOF_WALL_SEGMENT) || obj->isKindOf(KINDOF_WALL_HUB) ||
				obj->isKindOf(KINDOF_WALL_GATE) || obj->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) ||
				obj->isKindOf(KINDOF_BASE_FOUNDATION) || obj->isKindOf(KINDOF_BASE_SITE))
				continue;
			const Coord3D* pos = obj->getPosition();
			const PathfindCell* cell = pathfinder->getCell(LAYER_GROUND,
				REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE_F));
			if (cell && cell->getType() == PathfindCell::CELL_OBSTACLE)
				structures.push_back(obj);
		}
		Int structureOverlaps = 0;
		for (size_t i = 0; i < structures.size(); ++i)
		{
			const Object* a = structures[i];
			const Real ra = std::min(a->getGeometryInfo().getMajorRadius(),
				a->getGeometryInfo().getMinorRadius() > 0.0f ? a->getGeometryInfo().getMinorRadius() : a->getGeometryInfo().getMajorRadius());
			for (size_t j = i + 1; j < structures.size(); ++j)
			{
				const Object* b = structures[j];
				if (a->getProducerID() == b->getID() || b->getProducerID() == a->getID())
					continue;
				const Real rb = std::min(b->getGeometryInfo().getMajorRadius(),
					b->getGeometryInfo().getMinorRadius() > 0.0f ? b->getGeometryInfo().getMinorRadius() : b->getGeometryInfo().getMajorRadius());
				const Real dx = a->getPosition()->x - b->getPosition()->x;
				const Real dy = a->getPosition()->y - b->getPosition()->y;
				const Real limit = (ra + rb) * 0.45f;
				if (limit > 0.0f && dx * dx + dy * dy < limit * limit)
					++structureOverlaps;
			}
		}
		Int unitInFootprint = 0;
		for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || obj->isContained() || obj->isKindOf(KINDOF_STRUCTURE) ||
				!obj->isKindOf(KINDOF_SELECTABLE) || obj->isKindOf(KINDOF_IGNORED_IN_GUI) ||
				obj->isKindOf(KINDOF_UNATTACKABLE) || obj->isKindOf(KINDOF_AIRCRAFT) ||
				obj->isKindOf(KINDOF_NO_COLLIDE) || obj->isKindOf(KINDOF_INERT) ||
				obj->isKindOf(KINDOF_PROJECTILE) || !obj->getAIUpdateInterface() ||
				obj->getLayer() != LAYER_GROUND || obj->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY))
				continue;
			const Coord3D* pos = obj->getPosition();
			const PathfindCell* cell = pathfinder->getCell(LAYER_GROUND,
				REAL_TO_INT_FLOOR(pos->x / PATHFIND_CELL_SIZE_F), REAL_TO_INT_FLOOR(pos->y / PATHFIND_CELL_SIZE_F));
			if (!cell || cell->getType() != PathfindCell::CELL_OBSTACLE)
				continue;
			Object* owner = TheGameLogic->findObjectByID(cell->getObstacleID());
			if (!owner || owner->isEffectivelyDead() || !owner->isKindOf(KINDOF_STRUCTURE) ||
				owner->isKindOf(KINDOF_WALL_GATE) || owner->isKindOf(KINDOF_WALK_ON_TOP_OF_WALL) ||
				owner->isKindOf(KINDOF_BRIDGE) || owner->isKindOf(KINDOF_BASE_FOUNDATION) ||
				owner->isKindOf(KINDOF_BASE_SITE) || owner->isKindOf(KINDOF_CAPTUREFLAG) ||
				obj->getProducerID() == owner->getID() ||
				(owner->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) && obj->isKindOf(KINDOF_DOZER)))
				continue;
			const GeometryInfo probe(GEOMETRY_SPHERE, TRUE, 1.0f, 1.0f, 1.0f);
			PartitionFilterWouldCollide query(*pos, probe, 0.0f, TRUE);
			if (!query.allow(owner))
				continue;
			++unitInFootprint;
			std::fprintf(stderr, "TEST match-footprint-hit frame=%u unit=%u(%s) pos=%.2f,%.2f owner=%u(%s) owner_pos=%.2f,%.2f producer=%u\n",
				ctx.frame, static_cast<unsigned>(obj->getID()), obj->getTemplate()->getName().str(), pos->x, pos->y,
				static_cast<unsigned>(owner->getID()), owner->getTemplate()->getName().str(),
				owner->getPosition()->x, owner->getPosition()->y, static_cast<unsigned>(obj->getProducerID()));
		}
		std::fprintf(stderr, "TEST match-footprints frame=%u structure_overlaps=%d unit_in_footprint=%d\n",
			ctx.frame, structureOverlaps, unitInFootprint);
	});
}
}
