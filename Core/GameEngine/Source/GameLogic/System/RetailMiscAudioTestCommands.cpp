#include "PreRTS.h"

#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/MessageStream.h"
#include "Common/MiscAudio.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameLogic/Object.h"

#include <cstdio>
#include <string_view>

namespace
{
void traceMiscAudioFields()
{
	const MiscAudio* misc = TheAudio ? TheAudio->getMiscAudio() : nullptr;
	if (!misc)
		return;
	const struct
	{
		const char* field;
		const AudioEventRTS* event;
	} fields[] = {
		{"RallyPointSet", &misc->m_rallyPointSet},
		{"UnableToSetRallyPoint", &misc->m_unableToSetRallyPoint},
		{"BuildingPlacementSound", &misc->m_buildingPlacementSound},
		{"BadBuildingPlacementSound", &misc->m_badBuildingPlacementSound},
		{"WallPlacementSound", &misc->m_wallPlacementSound},
		{"EnabledHotKeyPressed", &misc->m_enabledHotKeyPressed},
		{"DisabledHotKeyPressed", &misc->m_disabledHotKeyPressed},
		{"DisabledButtonClicked", &misc->m_disabledButtonClicked},
		{"ComboBoxClick", &misc->m_comboBoxClick},
		{"BeaconPlacementFailed", &misc->m_beaconPlacementFailed},
	};
	for (const auto& entry : fields)
		std::fprintf(stderr, "AUDIO MISC field=%s event=%s\n", entry.field, entry.event->getEventName().str());
}

void construct(const RetailTestCommands::Context& ctx, GameMessage::Type type)
{
	Object* builder = ctx.requireObject(true);
	const ThingTemplate* building = TheThingFactory->findTemplate(ctx.argument, FALSE);
	if (!builder || !building || !TheMessageStream || !ctx.hasPosition)
		return;
	GameMessage* selection = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	selection->appendBooleanArgument(TRUE);
	selection->appendObjectIDArgument(builder->getID());
	const Coord3D start = ctx.groundLocation();
	GameMessage* order = TheMessageStream->appendMessage(type);
	order->appendIntegerArgument(building->getTemplateID());
	order->appendLocationArgument(start);
	order->appendRealArgument(0.0f);
	if (type == GameMessage::MSG_DOZER_CONSTRUCT_LINE)
	{
		Coord3D end = start;
		end.x += building->getTemplateGeometryInfo().getMajorRadius() * 4.0f;
		order->appendLocationArgument(end);
	}
}

void clickDisabledButton(const RetailTestCommands::Context& ctx)
{
	if (!TheWindowManager)
		return;
	GameWindow* parent = TheWindowManager->winCreate(nullptr, WIN_STATUS_ENABLED, 0, 0, 64, 64, nullptr);
	if (!parent)
		return;
	GameWindow* child = TheWindowManager->winCreate(parent, 0, 8, 8, 16, 16, nullptr);
	const GameWindow* hit = child ? parent->winPointInChild(12, 12, FALSE, TRUE) : nullptr;
	std::fprintf(stderr, "AUDIO MISC frame=%u disabled-click hit-parent=%d\n", ctx.frame, hit == parent);
	TheWindowManager->winDestroy(parent);
}

void handleMiscAudio(const RetailTestCommands::Context& ctx)
{
	const std::string_view cmd = ctx.action.substr(std::string_view("audio-misc-").size());
	if (cmd == "fields")
		traceMiscAudioFields();
	else if (cmd == "build")
		construct(ctx, GameMessage::MSG_DOZER_CONSTRUCT);
	else if (cmd == "wall")
		construct(ctx, GameMessage::MSG_DOZER_CONSTRUCT_LINE);
	else if (cmd == "rally")
	{
		Object* building = ctx.requireObject(true);
		if (!building || !TheMessageStream || !ctx.hasPosition)
			return;
		GameMessage* rally = TheMessageStream->appendMessage(GameMessage::MSG_SET_RALLY_POINT);
		rally->appendObjectIDArgument(building->getID());
		rally->appendLocationArgument(ctx.groundLocation());
	}
	else if (cmd == "disabled-click")
		clickDisabledButton(ctx);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMiscAudioTestCommands()
{
#if !RTS_GENERALS
	registerPrefix("audio-misc-", handleMiscAudio);
#endif
}
}
