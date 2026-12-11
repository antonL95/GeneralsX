#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameClient/View.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameClient/Display.h"
#include "GameClient/VideoPlayer.h"
#include "Common/Player.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/PartitionManager.h"
#include <cstdlib>
#include <string_view>
#include "Common/SpecialPower.h"
#include "Common/Team.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Module/RotwkAbilityModules.h"
#include "GameLogic/ScriptActions.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
void deselect(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit)
		return;
	ctx.selectObject(unit);
	const Int before = TheInGameUI->getSelectCount();
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(506);
	if (type >= 0)
	{
		auto *action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
		TheScriptEngine->friend_executeAction(action);
		deleteInstance(action);
	}
	RetailTestCommands::deferAfterDrain([frame = ctx.frame, before]()
	{
		std::fprintf(stderr, "TEST script-deselect frame=%u before=%d after=%d\n",
			frame, before, TheInGameUI->getSelectCount());
	});
}

void restoreTwice(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit || !unit->getDrawable())
		return;
	ctx.selectObject(unit);
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::PreserveSelection, unit->getID()});
	TheInGameUI->deselectDrawable(unit->getDrawable());
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::RestoreSelection, unit->getID(), 0, INVALID_DRAWABLE_ID});
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::RestoreSelection, unit->getID(), 0, INVALID_DRAWABLE_ID});
	RetailTestCommands::deferAfterDrain([frame = ctx.frame, id = unit->getID()]()
	{
		const Object *current = TheGameLogic->findObjectByID(id);
		const Drawable *draw = current ? current->getDrawable() : nullptr;
		std::fprintf(stderr, "TEST selection-restore-twice frame=%u selected=%d\n", frame, draw && draw->isSelected() ? 1 : 0);
	});
}

void deselectCondition(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit || !TheScriptConditions || !TheScriptEngine || !TheInGameUI)
		return;
	const AsciiString unitName("SelectSameFrameFixtureUnit");
	unit->setName(unitName);
	ctx.selectObject(unit);
	const GameMode prevMode = TheGameLogic->getGameMode();
	TheGameLogic->setGameMode(GAME_SINGLE_PLAYER);
	auto *cond = newInstance(Condition)(Condition::NAMED_SELECTED);
	cond->getParameter(0)->friend_setString(unitName);
	const Bool before = TheScriptConditions->evaluateCondition(cond);
	auto *hideAction = newInstance(ScriptAction)(ScriptAction::HIDE_UI);
	TheScriptEngine->friend_executeAction(hideAction);
	deleteInstance(hideAction);
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(506);
	if (type >= 0)
	{
		auto *action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
		TheScriptEngine->friend_executeAction(action);
		deleteInstance(action);
	}
	const Bool after = TheScriptConditions->evaluateCondition(cond);
	const Bool uiHiddenMid = TheInGameUI->isScriptUiHidden();
	deleteInstance(cond);
	TheGameLogic->setGameMode(prevMode);
	auto *showAction = newInstance(ScriptAction)(ScriptAction::SHOW_UI);
	TheScriptEngine->friend_executeAction(showAction);
	deleteInstance(showAction);
	std::fprintf(stderr, "TEST script-deselect-condition frame=%u before=%d after=%d uiHiddenMid=%d\n",
		ctx.frame, before, after, uiHiddenMid);
}
}

namespace
{
namespace CameraEnteredArea
{
#if RTS_ZEROHOUR


namespace
{
void checkCameraEnteredArea(const RetailTestCommands::Context &ctx)
{
	auto *area = newInstance(PolygonTrigger)(4, 1);
	area->setTriggerName("CameraEnteredAreaFixture");
	area->addPoint({100, 100, 0});
	area->addPoint({150, 100, 0});
	area->addPoint({150, 150, 0});
	area->addPoint({100, 150, 0});
	PolygonTrigger::addPolygonTrigger(area);

	auto *script = newInstance(Script);
	auto *clause = newInstance(OrCondition);
	auto *condition = newInstance(Condition)(Condition::CAMERA_ENTERED_AREA);
	condition->getParameter(0)->friend_setString(area->getTriggerName());
	clause->setFirstAndCondition(condition);
	script->setOrCondition(clause);

	const Coord3D previous = TheTacticalView->getPosition();
	const Bool hadSampled = TheScriptEngine->hasSampledCameraPosition();
	const Coord3D previousSampled = TheScriptEngine->getSampledCameraPosition();
	TheTacticalView->setPosition({125.0f, 125.0f, 100.0f});
	const Bool unsampled = TheScriptEngine->evaluateConditions(script);
	TheScriptEngine->setSampledCameraPosition(TheTacticalView->getPosition());
	const Bool inside = TheScriptEngine->evaluateConditions(script);
	const GameMode mode = TheGameLogic->getGameMode();
	TheGameLogic->setGameMode(GAME_LAN);
	const Bool multiplayer = TheScriptEngine->evaluateConditions(script);
	TheGameLogic->setGameMode(GAME_REPLAY);
	const Bool replay = TheScriptEngine->evaluateConditions(script);
	TheGameLogic->setGameMode(mode);
	TheTacticalView->setPosition({160.0f, 125.0f, 100.0f});
	TheScriptEngine->setSampledCameraPosition(TheTacticalView->getPosition());
	const Bool outside = TheScriptEngine->evaluateConditions(script);
	TheTacticalView->setPosition(previous);
	if (hadSampled)
		TheScriptEngine->setSampledCameraPosition(previousSampled);
	else
		TheScriptEngine->clearSampledCameraPosition();

	deleteInstance(script);
	PolygonTrigger::removePolygonTrigger(area);
	deleteInstance(area);
	std::fprintf(stderr, "TEST camera-entered-area frame=%u inside=%d outside=%d multiplayer=%d replay=%d unsampled=%d\n",
		ctx.frame, inside, outside, multiplayer, replay, unsampled);
}
}
#endif

void registerActions()
{
	using namespace RetailTestCommands;
#if RTS_ZEROHOUR
	registerAction("camera-entered-area-check", checkCameraEnteredArea);
#endif
}
}

namespace CameraRestriction
{
#if RTS_ZEROHOUR


namespace
{
const char *const areaName = "CameraRestrictionFixture";

PolygonTrigger *makeArea()
{
	auto *area = newInstance(PolygonTrigger)(8, 78002);
	area->setTriggerName(areaName);
	area->addPoint({200, 200, 0});
	area->addPoint({400, 200, 0});
	area->addPoint({400, 400, 0});
	area->addPoint({350, 400, 0});
	area->addPoint({350, 250, 0});
	area->addPoint({250, 250, 0});
	area->addPoint({250, 400, 0});
	area->addPoint({200, 400, 0});
	PolygonTrigger::addPolygonTrigger(area);
	return area;
}

void restrictCamera(const RetailTestCommands::Context &ctx)
{
	auto *area = makeArea();
	const Coord3D previous = TheTacticalView->getPosition();
	TheTacticalView->setPosition({450.0f, 300.0f, 0.0f});
	auto *action = newInstance(ScriptAction)(ScriptAction::CAMERA_RESTRICT_TO_AREA);
	action->getParameter(0)->friend_setString(areaName);
	TheScriptEngine->friend_executeAction(action);
	deleteInstance(action);
	RetailTestCommands::deferAfterDrain([frame = ctx.frame, area, previous]()
	{
		const Bool inside = area->pointInTrigger(TheTacticalView->getPosition());
		TheTacticalView->setPosition(previous);
		PolygonTrigger::removePolygonTrigger(area);
		deleteInstance(area);
		std::fprintf(stderr, "TEST camera-restriction-arm frame=%u inside=%d\n", frame, inside);
	});
}

void logCheckCamera(UnsignedInt frame)
{
	auto *area = makeArea();
	const Coord3D previous = TheTacticalView->getPosition();
	TheTacticalView->setPosition({450.0f, 300.0f, 0.0f});
	TheTacticalView->updateView();
	const Bool inside = area->pointInTrigger(TheTacticalView->getPosition());
	TheTacticalView->setPosition(previous);
	PolygonTrigger::removePolygonTrigger(area);
	deleteInstance(area);
	std::fprintf(stderr, "TEST camera-restriction-check frame=%u inside=%d\n", frame, inside);
}

void checkCamera(const RetailTestCommands::Context &ctx)
{
	RetailTestCommands::deferAfterDrain([frame = ctx.frame]()
	{
		logCheckCamera(frame);
	});
}

void releaseCamera(const RetailTestCommands::Context &ctx)
{
	auto *action = newInstance(ScriptAction)(ScriptAction::CAMERA_REMOVE_AREA_RESTRICTION);
	TheScriptEngine->friend_executeAction(action);
	deleteInstance(action);
	checkCamera(ctx);
}

void slideCamera(const RetailTestCommands::Context &ctx)
{
	auto *area = makeArea();
	const Coord3D previous = TheTacticalView->getPosition();

	TheTacticalView->setPosition({380.0f, 300.0f, 0.0f});
	TheTacticalView->updateView();
	TheTacticalView->setPosition({430.0f, 350.0f, 0.0f});
	TheTacticalView->updateView();
	const Coord3D slid = TheTacticalView->getPosition();
	const Bool clamp = area->pointInTrigger(slid) && slid.x > 395.0f && slid.x < 400.0f;
	const Bool slide = slid.y > 330.0f && slid.y < 345.0f;

	auto *probeArea = newInstance(PolygonTrigger)(4, 78003);
	probeArea->setTriggerName("CameraRestrictionProbeFixture");
	const Int px = static_cast<Int>(previous.x);
	const Int py = static_cast<Int>(previous.y);
	probeArea->addPoint({px - 100, py - 100, 0});
	probeArea->addPoint({px + 100, py - 100, 0});
	probeArea->addPoint({px + 100, py + 100, 0});
	probeArea->addPoint({px - 100, py + 100, 0});
	PolygonTrigger::addPolygonTrigger(probeArea);

	TheTacticalView->setPosition(previous);
	TheTacticalView->setScriptCameraArea(probeArea->getTriggerName());
	TheTacticalView->setPosition({previous.x + 140.0f, previous.y, 0.0f});
	TheTacticalView->updateView();
	const Coord3D probed = TheTacticalView->getPosition();
	const Bool probe = probeArea->pointInTrigger(probed) && probed.x > previous.x + 40.0f && probed.x < previous.x + 100.0f;

	TheTacticalView->setPosition({300.0f, 225.0f, 0.0f});
	TheTacticalView->setScriptCameraArea(areaName);
	TheTacticalView->setPosition(previous);
	PolygonTrigger::removePolygonTrigger(probeArea);
	deleteInstance(probeArea);
	PolygonTrigger::removePolygonTrigger(area);
	deleteInstance(area);
	std::fprintf(stderr, "TEST camera-restriction-slide frame=%u clamp=%d slide=%d probe=%d\n",
		ctx.frame, clamp, slide, probe);
}
}
#endif

void registerActions()
{
	using namespace RetailTestCommands;
#if RTS_ZEROHOUR
	registerAction("camera-restriction-arm", restrictCamera);
	registerAction("camera-restriction-check", checkCamera);
	registerAction("camera-restriction-release", releaseCamera);
	registerAction("camera-restriction-slide", slideCamera);
#endif
}
}

namespace PlayMovieInGame
{
#if RTS_ZEROHOUR


namespace
{
void checkPlayMovieInGame(const RetailTestCommands::Context &ctx)
{
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(368);
	const Bool registered = type >= 0;

	VideoStreamInterface *stream = TheVideoPlayer ? TheVideoPlayer->open("LoadingRing") : nullptr;
	const Bool streamOk = stream != nullptr && stream->width() > 0 && stream->height() > 0;
	if (stream)
		stream->close();

	Bool executed = FALSE;
	if (registered)
	{
		auto *action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
		action->getParameter(0)->friend_setString("LoadingRing");
		action->getParameter(1)->friend_setInt(0);
		TheScriptEngine->friend_executeAction(action);
		action->getParameter(1)->friend_setInt(1);
		TheScriptEngine->friend_executeAction(action);
		deleteInstance(action);
		if (TheDisplay)
			TheDisplay->stopMovie();
		executed = TRUE;
	}

	std::fprintf(stderr, "TEST play-movie-in-game frame=%u registered=%d stream=%d executed=%d\n",
		ctx.frame, registered, streamOk, executed);
}
}
#endif

void registerActions()
{
	using namespace RetailTestCommands;
#if RTS_ZEROHOUR
	registerAction("play-movie-in-game-check", checkPlayMovieInGame);
#endif
}
}

namespace MapScriptShroud
{
#if RTS_ZEROHOUR


namespace
{
const char* const revealArea = "MapScriptShroudRevealArea";
const char* const overlapArea = "MapScriptShroudOverlapArea";
const char* const pathArea = "MapScriptShroudPathArea";
const char* const firstLook = "MapScriptShroudFirstLook";
const char* const secondLook = "MapScriptShroudSecondLook";

void addArea(const char* name, std::initializer_list<ICoord3D> points)
{
	if (PolygonTrigger::findByName(name))
		return;
	auto* area = newInstance(PolygonTrigger)(static_cast<Int>(points.size()));
	area->setTriggerName(name);
	for (const ICoord3D& point : points)
		area->addPoint(point);
	PolygonTrigger::addPolygonTrigger(area);
}

void areas(const RetailTestCommands::Context&)
{
	addArea(revealArea, {{720, 105, 0}, {850, 105, 0}, {850, 155, 0}, {780, 155, 0}, {780, 230, 0}, {720, 230, 0}});
	addArea(overlapArea, {{785, 110, 0}, {845, 110, 0}, {845, 145, 0}, {785, 145, 0}});
	addArea(pathArea, {{660, 250, 0}, {680, 250, 0}, {680, 305, 0}, {660, 305, 0}});
}

void run(const char* name, const char* first, const char* second, const char* third, Int enabled = 0)
{
	for (Int i = 0; i < ScriptEngine::getActionTemplateCount(); ++i)
	{
		if (TheScriptEngine->getActionTemplate(i)->m_internalName != name)
			continue;
		auto* action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(i));
		action->getParameter(0)->friend_setString(first);
		if (Parameter* parameter = action->getParameter(1))
		{
			parameter->friend_setString(second);
			parameter->friend_setInt(enabled);
		}
		if (Parameter* parameter = action->getParameter(2))
			parameter->friend_setString(third);
		TheScriptEngine->friend_executeAction(action, nullptr);
		deleteInstance(action);
		return;
	}
}

void reveal(const RetailTestCommands::Context&)
{
	run("MAP_REVEAL_PERMANENTLY_IN_TRIGGER", revealArea, "PlyrCivilian", firstLook);
	run("MAP_REVEAL_PERMANENTLY_IN_TRIGGER", revealArea, "PlyrCivilian", firstLook);
	run("MAP_REVEAL_PERMANENTLY_IN_TRIGGER", overlapArea, "PlyrCivilian", secondLook);
	run("HUMAN_IMPASSABLE_AREA", pathArea, "", "", TRUE);
}

void undoFirst(const RetailTestCommands::Context&)
{
	run("MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER", firstLook, "", "");
	run("MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER", firstLook, "", "");
}

void undoSecond(const RetailTestCommands::Context&)
{
	run("MAP_UNDO_REVEAL_PERMANENTLY_IN_TRIGGER", secondLook, "", "");
	run("HUMAN_IMPASSABLE_AREA", pathArea, "", "", FALSE);
}

void probe(const RetailTestCommands::Context& ctx)
{
	const Player* viewer = ctx.findPlayer("PlyrCivilian");
	Object* human = ctx.requireObject();
	Object* other = ctx.findTarget("PlyrCreeps:MapScriptShroudFixtureUnit:0", true);
	if (!viewer || !human || !other)
		return;
	const auto clear = [viewer](Real x, Real y) {
		const Coord3D spot{x, y, 0.0f};
		return ThePartitionManager->getShroudStatusForPlayer(viewer->getPlayerIndex(), &spot) == CELLSHROUD_CLEAR;
	};
	const auto canCross = [](const Object& unit) {
		Coord3D destination = *unit.getPosition();
		destination.x = 690.0f;
		return TheAI->pathfinder()->isMovementSegmentPassable(&unit, LOCOMOTORSURFACE_GROUND, LAYER_GROUND,
			*unit.getPosition(), destination, TRUE);
	};
	const auto canReach = [](Object& unit) {
		Coord3D destination = *unit.getPosition();
		destination.x = 675.0f;
		return TheAI->pathfinder()->slowDoesPathExist(&unit, unit.getPosition(), &destination);
	};
	const Bool humanGoal = canReach(*human);
	const Bool otherGoal = canReach(*other);
	std::fprintf(stderr, "TEST map-script-shroud frame=%u first=%d overlap=%d notch=%d human=%d other=%d humanGoal=%d otherGoal=%d\n",
		ctx.frame, clear(745, 175), clear(810, 125), clear(815, 195), canCross(*human), canCross(*other), humanGoal, otherGoal);
}

void cleanup(const RetailTestCommands::Context&)
{
	for (const char* name : {revealArea, overlapArea, pathArea})
	{
		PolygonTrigger* area = PolygonTrigger::findByName(name);
		if (!area)
			continue;
		PolygonTrigger::removePolygonTrigger(area);
		deleteInstance(area);
	}
}
}
#endif

void registerActions()
{
	using namespace RetailTestCommands;
#if RTS_ZEROHOUR
	registerAction("map-script-shroud-areas", areas);
	registerAction("map-script-shroud-reveal", reveal);
	registerAction("map-script-shroud-undo-first", undoFirst);
	registerAction("map-script-shroud-undo-second", undoSecond);
	registerAction("map-script-shroud-probe", probe);
	registerAction("map-script-shroud-cleanup", cleanup);
#endif
}
}

namespace MapScriptPowers
{
namespace
{
const char powerName[] = "MapScriptPowerFixture";
const char buttonName[] = "MapScriptPowerButton";
const char waypointName[] = "SpawnPoint_SkirmishGollum_3";

void runScriptPower(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;
	Int opcode = std::atoi(ctx.argument);
	const Bool disable = opcode == -482;
	if (disable)
		opcode = 482;
	const Int mapped = ScriptEngine::findRotwkActionByRetailIndex(opcode);
	if (mapped < 0)
	{
		std::fprintf(stderr, "TEST map-script-power unregistered %d\n", opcode);
		return;
	}

	Object* subject = opcode == 482 ? source : ctx.findTarget("PlyrCreeps:MapScriptPowerReference:0", true);
	if (!subject)
		return;

	auto* action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(mapped));
	if (opcode == 482)
	{
		action->getParameter(0)->friend_setString("<This Team>");
		action->getParameter(1)->friend_setString(buttonName);
		action->getParameter(2)->friend_setInt(!disable);
	}
	else
	{
		action->getParameter(0)->friend_setString(source->getControllingPlayer()->getPlayerName());
		action->getParameter(1)->friend_setString(powerName);
		if (opcode == 445 || opcode == 446)
		{
			action->getParameter(2)->friend_setString("MapScriptPowerTarget");
			action->getParameter(3)->friend_setString("<This Team>");
			if (opcode == 446)
				action->getParameter(4)->friend_setString("Player_1");
		}
		else
			action->getParameter(2)->friend_setString(AsciiString(opcode == 571 ? waypointName : "<This Team>"));
	}

	Team* original = subject->getTeam();
	Team* team = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(original->getPrototype()));
	subject->setTemporaryTeam(team);
	TheScriptEngine->friend_executeAction(action, team);
	subject->setTemporaryTeam(original);
	deleteInstance(team);
	deleteInstance(action);
}

void probeScriptPower(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject();
	if (!source)
		return;
	if (ctx.action == "map-script-power-auto")
	{
		const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(powerName);
		const AutoAbilityBehavior* behavior = AutoAbilityBehavior::find(source, power);
		const CommandButton* button = TheRetailCommandCatalog ? TheRetailCommandCatalog->findCommandButton(buttonName) : nullptr;
		std::fprintf(stderr, "TEST map-script-power auto %u %d power=%d behavior=%d button=%d auto=%d\n",
			ctx.frame, behavior && behavior->isAutoActive(), power != nullptr, behavior != nullptr, button != nullptr, button && button->isAutoAbility());
		return;
	}

	const std::string_view name = ctx.argument;
	const Coord3D* position = nullptr;
	if (name == "waypoint")
	{
		if (const Waypoint* waypoint = TheTerrainLogic->getWaypointByName(waypointName))
			position = waypoint->getLocation();
	}
	else
	{
		const char* target = name == "team" ? "PlyrCreeps:MapScriptPowerReference:0" :
			name == "nearest" ? "PlyrCreeps:MapScriptPowerTarget:0" : "Player_1:MapScriptPowerTarget:0";
		if (const Object* object = ctx.findTarget(target, true))
			position = object->getPosition();
	}
	const Coord3D& actual = *source->getPosition();
	const Bool atTarget = position && actual.x == position->x && actual.y == position->y;
	std::fprintf(stderr, "TEST map-script-power marker %u %s %d\n", ctx.frame, ctx.argument, atTarget);
}
}

void registerActions()
{
	using namespace RetailTestCommands;
	registerAction("map-script-power-fire", runScriptPower);
	registerAction("map-script-power-marker", probeScriptPower);
	registerAction("map-script-power-auto", probeScriptPower);
}
}
}

namespace RetailTestCommands
{
void registerRetailScriptDeselectTestCommands()
{
	registerAction("script-deselect", deselect);
	registerAction("script-deselect-condition", deselectCondition);
	registerAction("selection-restore-twice", restoreTwice);
	CameraEnteredArea::registerActions();
	CameraRestriction::registerActions();
	PlayMovieInGame::registerActions();
	MapScriptShroud::registerActions();
	MapScriptPowers::registerActions();
}
}
