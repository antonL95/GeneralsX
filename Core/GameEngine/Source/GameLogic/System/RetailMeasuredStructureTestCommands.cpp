#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <set>
#include <string>
#include <vector>

#include "Common/MessageStream.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"

namespace
{
struct WatchedStructure
{
	ObjectID id = INVALID_ID;
	std::string lane;
	std::string templateName;
	Real maxHealth = 0.0f;
};

struct HealthSample
{
	UnsignedInt frame = 0;
	std::string lane;
	std::string templateName;
	Real health = 0.0f;
	Real maxHealth = 0.0f;
};

struct MoneySample
{
	UnsignedInt frame = 0;
	std::string player;
	UnsignedInt money = 0;
};

struct Press
{
	UnsignedInt frame = 0;
	std::string lane;
	std::string button;
	std::string result;
};

bool s_watching = false;
std::string s_sceneId;
std::string s_playerName;
Int s_playerIndex = -1;
std::vector<WatchedStructure> s_structures;
std::set<ObjectID> s_known;
std::vector<HealthSample> s_health;
std::vector<MoneySample> s_money;
std::vector<Press> s_presses;

void clearState()
{
	s_watching = false;
	s_sceneId.clear();
	s_playerName.clear();
	s_playerIndex = -1;
	s_structures.clear();
	s_known.clear();
	s_health.clear();
	s_money.clear();
	s_presses.clear();
}

void watchCommand(const RetailTestCommands::Context& ctx)
{
	clearState();
	if (!ctx.player)
		return;
	s_watching = true;
	s_playerName = std::string(ctx.playerName);
	s_playerIndex = ctx.player->getPlayerIndex();
	s_sceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "scene";
}

const char* availabilityName(CommandAvailability availability)
{
	switch (availability)
	{
		case COMMAND_RESTRICTED:
			return "restricted";
		case COMMAND_HIDDEN:
			return "hidden";
		case COMMAND_NOT_READY:
			return "not-ready";
		case COMMAND_CANT_AFFORD:
			return "cant-afford";
		case COMMAND_PASSIVE:
			return "passive";
		default:
			return "available";
	}
}

Int slotOf(const CommandSet* set, const char* buttonName)
{
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* button = set->getCommandButton(slot);
		if (button && button->getName().compareNoCase(buttonName) == 0)
			return slot;
	}
	return -1;
}

GameMessage* appendFor(const Object* object, GameMessage::Type type)
{
	GameMessage* message = TheMessageStream->appendMessage(type);
	message->friend_setPlayerIndex(object->getControllingPlayer()->getPlayerIndex());
	return message;
}

void select(const Object* object)
{
	GameMessage* message = appendFor(object, GameMessage::MSG_CREATE_SELECTED_GROUP);
	message->appendBooleanArgument(TRUE);
	message->appendObjectIDArgument(object->getID());
}

std::string issue(Object* object, const CommandButton* button, Int slot)
{
	switch (button->getCommandType())
	{
		case GUI_COMMAND_UNIT_BUILD:
		{
			ProductionUpdateInterface* production = object->getProductionUpdateInterface();
			if (!production || !button->getThingTemplate())
				return "refused:no-production";
			select(object);
			GameMessage* message = appendFor(object, GameMessage::MSG_QUEUE_UNIT_CREATE);
			message->appendIntegerArgument(button->getThingTemplate()->getTemplateID());
			message->appendIntegerArgument(production->requestUniqueUnitID());
			return "issued";
		}
		case GUI_COMMAND_START_SELF_REPAIR:
		{
			GameMessage* message = appendFor(object, GameMessage::MSG_DO_REPAIR);
			message->appendObjectIDArgument(object->getID());
			message->appendIntegerArgument(button->getCommandType());
			return "issued";
		}
		case GUI_COMMAND_SPECIAL_POWER:
		case GUI_COMMAND_SPECIAL_POWER_TOGGLE:
		{
			const CommandButton* effective = button->getCommandType() == GUI_COMMAND_SPECIAL_POWER_TOGGLE
				? button->resolveRetailToggleButton(object) : button;
			const SpecialPowerTemplate* power = effective ? effective->getSpecialPowerTemplate() : nullptr;
			if (!power || BitIsSet(effective->getOptions(), COMMAND_OPTION_NEED_TARGET))
				return "unsupported";
			GameMessage* message = appendFor(object, GameMessage::MSG_DO_SPECIAL_POWER);
			message->appendIntegerArgument(power->getID());
			message->appendIntegerArgument(effective->getOptions());
			message->appendObjectIDArgument(object->getID());
			return "issued";
		}
		case GUI_COMMAND_HORDE_TOGGLE_FORMATION:
		{
			if (slot < 0)
				return "refused:no-button";
			select(object);
			GameMessage* message = appendFor(object, GameMessage::MSG_RETAIL_HORDE_COMMAND);
			message->appendObjectIDArgument(object->getID());
			message->appendIntegerArgument(slot);
			message->appendIntegerArgument(-1);
			return "issued";
		}
		case GUI_COMMAND_SET_STANCE:
		{
			if (button->getStances().empty())
				return "unsupported";
			select(object);
			appendFor(object, GameMessage::MSG_SET_STANCE)->appendIntegerArgument(button->getStances().front());
			return "issued";
		}
		default:
			return "unsupported";
	}
}

std::string press(const char* objectName, const char* buttonName)
{
	if (!TheScriptEngine || !TheControlBar)
		return "refused:no-object";
	Object* object = TheScriptEngine->getUnitNamed(AsciiString(objectName));
	if (!object || object->isEffectivelyDead())
		return "refused:no-object";
	if (!object->getControllingPlayer())
		return "refused:no-player";
	const Int slot = slotOf(TheControlBar->findCommandSet(object->getCommandSetString()), buttonName);
	const CommandButton* button = TheControlBar->findCommandButton(AsciiString(buttonName));
	if (!button || (slot < 0 && !(button->getCommandType() == GUI_COMMAND_SET_STANCE && StancesBehavior::find(object))))
		return "refused:no-button";
	const CommandAvailability availability = TheControlBar->queryRetailCommandAvailability(button, object);
	if (availability != COMMAND_AVAILABLE && availability != COMMAND_ACTIVE)
		return std::string("refused:") + availabilityName(availability);
	return issue(object, button, slot);
}

void pressCommand(const RetailTestCommands::Context& ctx)
{
	s_presses.push_back({ctx.frame, ctx.targetName, ctx.argument, press(ctx.targetName, ctx.argument)});
	std::fprintf(stderr, "TEST measured-structure-press %u %s %s %s\n", ctx.frame, ctx.targetName, ctx.argument,
		s_presses.back().result.c_str());
	std::fflush(stderr);
}

void discoverStructures()
{
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->getName().isEmpty() || !obj->getBodyModule() ||
			!s_known.insert(obj->getID()).second)
			continue;
		s_structures.push_back({obj->getID(), obj->getName().str(), obj->getTemplate()->getName().str(),
			obj->getBodyModule()->getMaxHealth()});
	}
}

void reportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_sceneId;
	if (FILE* out = (path && *path) ? std::fopen(path, "a") : nullptr)
	{
		for (const HealthSample& sample : s_health)
		{
			const std::string key = sample.lane + ":" + std::to_string(sample.frame);
			std::fprintf(out, "%s\tstructure-health\t%s\ttemplate\t%s\n", sid.c_str(), key.c_str(), sample.templateName.c_str());
			std::fprintf(out, "%s\tstructure-health\t%s\thealth\t%.6g\n", sid.c_str(), key.c_str(), sample.health);
			std::fprintf(out, "%s\tstructure-health\t%s\tmax_health\t%.6g\n", sid.c_str(), key.c_str(), sample.maxHealth);
		}
		for (const MoneySample& sample : s_money)
			std::fprintf(out, "%s\tresources\t%s:%u\tmoney\t%u\n", sid.c_str(), sample.player.c_str(), sample.frame, sample.money);
		for (std::size_t i = 0; i < s_presses.size(); ++i)
		{
			const Press& pressed = s_presses[i];
			const std::string key = pressed.lane + ":" + pressed.button + ":" + std::to_string(i + 1);
			std::fprintf(out, "%s\tpress\t%s\tframe\t%u\n", sid.c_str(), key.c_str(), pressed.frame);
			std::fprintf(out, "%s\tpress\t%s\tresult\t%s\n", sid.c_str(), key.c_str(), pressed.result.c_str());
		}
		std::fclose(out);
	}
	std::fprintf(stderr, "TEST measured-structure %s structures=%zu samples=%zu presses=%zu\n", sid.c_str(),
		s_structures.size(), s_health.size(), s_presses.size());
	std::fflush(stderr);
}
}

namespace RetailTestCommands
{
void runMeasuredStructureWatch(unsigned int frame)
{
	if (!s_watching || !TheGameLogic || !ThePlayerList || s_playerIndex < 0)
		return;
	discoverStructures();
	for (const WatchedStructure& structure : s_structures)
	{
		const Object* obj = TheGameLogic->findObjectByID(structure.id);
		const BodyModuleInterface* body = obj ? obj->getBodyModule() : nullptr;
		s_health.push_back({frame, structure.lane, structure.templateName, body ? body->getHealth() : 0.0f,
			body ? body->getMaxHealth() : structure.maxHealth});
	}
	if (Player* player = ThePlayerList->getNthPlayer(s_playerIndex))
		s_money.push_back({frame, s_playerName, player->getMoney()->countMoney()});
}

void registerRetailMeasuredStructureTestCommands()
{
	registerSceneReset(clearState);
	registerAction("measured-structure-watch", watchCommand);
	registerAction("measured-structure-press", pressCommand);
	registerAction("measured-structure-report", reportCommand);
}
}
