#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/RetailSpellReason.h"

#include <cstdio>

#include "Common/ActionManager.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

namespace
{
const CommandButton* findSpellButton(const Object* book, const SpecialPowerTemplate* power)
{
	if (!book || !power || !TheControlBar)
		return nullptr;
	const CommandSet* set = TheControlBar->findCommandSet(book->getCommandSetString());
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* btn = set->getCommandButton(slot);
		if (btn && btn->getSpecialPowerTemplate() == power)
			return btn;
	}
	return nullptr;
}

void spellReasonCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.targetName || !*ctx.targetName || !TheSpecialPowerStore)
		return;
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.targetName);
	const Bool timerExisted = power && ctx.player->hasSharedSpecialPowerTimer(power);
	const RetailTestCommands::SpellCast cast =
		RetailTestCommands::resolveSpellCast(*ctx.player, ctx.targetName, ctx.argument ? ctx.argument : "");
	const char* refusal = nullptr;
	const bool allowed = RetailTestCommands::checkSpellCast(cast, &refusal);
	const std::string result = RetailTestCommands::describeSpellCheck(cast, ctx.frame, allowed, refusal);
	if (power && !timerExisted)
		ctx.player->dropSharedSpecialPowerTimer(power);
	std::fprintf(stderr, "TEST spell-reason power=%s %s\n", ctx.targetName, result.c_str());
}
}

namespace RetailTestCommands
{
Object* findLivingByTemplate(const Player* player, const char* templateName)
{
	if (!TheGameLogic || !player || !templateName || !*templateName)
		return nullptr;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != player || !obj->getTemplate())
			continue;
		if (obj->getTemplate()->getName().compareNoCase(templateName) == 0)
			return obj;
	}
	return nullptr;
}

bool parseWorldPoint(const char* text, Coord3D& out)
{
	if (!text || !*text)
		return false;
	Real x = 0.0f;
	Real y = 0.0f;
	if (std::sscanf(text, "%f,%f", &x, &y) != 2)
		return false;
	out.x = x;
	out.y = y;
	out.z = TheTerrainLogic ? TheTerrainLogic->getGroundHeight(x, y) : 0.0f;
	return true;
}

SpellCast resolveSpellCast(const Player& player, const char* powerName, std::string_view argument)
{
	SpellCast cast;
	cast.book = player.getRetailSpellBook();
	cast.power = TheSpecialPowerStore ? TheSpecialPowerStore->findSpecialPowerTemplate(powerName) : nullptr;
	cast.module = (cast.book && cast.power) ? cast.book->getSpecialPowerModule(cast.power) : nullptr;
	if (!cast.module)
		return cast;
	cast.button = findSpellButton(cast.book, cast.power);
	cast.options = cast.button ? cast.button->getOptions() : 0;

	const std::string arg(argument);
	if (arg == "none" || arg.empty())
	{
		cast.aim = SpellAim::Self;
		cast.point = *cast.book->getPosition();
	}
	else if (arg.rfind("own:", 0) == 0)
	{
		Object* own = findLivingByTemplate(&player, arg.c_str() + 4);
		if (!own)
		{
			cast.aim = SpellAim::MissingOwnObject;
			return cast;
		}
		cast.point = *own->getPosition();
		if (BitIsSet(cast.options, COMMAND_OPTION_NEED_OBJECT_TARGET))
		{
			cast.aim = SpellAim::AtObject;
			cast.target = own;
		}
		else
			cast.aim = SpellAim::AtLocation;
	}
	else if (arg.rfind("pos:", 0) == 0)
	{
		cast.aim = SpellAim::AtLocation;
		cast.point = {150.0f, 1230.0f, 0.0f};
		parseWorldPoint(arg.c_str() + 4, cast.point);
	}
	return cast;
}

bool checkSpellCast(const SpellCast& cast, const char** refusal)
{
	if (!cast.module)
		return false;
	switch (cast.aim)
	{
		case SpellAim::Self:
			return cast.button ? cast.button->canCastRetailSpell(cast.book, nullptr, &cast.point, refusal) :
				(TheActionManager && TheActionManager->canDoSpecialPower(cast.book, cast.power, CMD_FROM_PLAYER,
					cast.options, true, refusal));
		case SpellAim::AtObject:
			return cast.button ? cast.button->canCastRetailSpell(cast.book, cast.target, &cast.point, refusal) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtObject(cast.book, cast.target, CMD_FROM_PLAYER,
					cast.power, cast.options, true, refusal));
		case SpellAim::AtLocation:
			return cast.button ? cast.button->canCastRetailSpell(cast.book, nullptr, &cast.point, refusal) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(cast.book, &cast.point, CMD_FROM_PLAYER,
					cast.power, nullptr, cast.options, true, refusal));
		case SpellAim::MissingOwnObject:
		case SpellAim::Unknown:
			break;
	}
	return false;
}

void fireSpellCast(const SpellCast& cast)
{
	switch (cast.aim)
	{
		case SpellAim::Self:
			cast.book->doSpecialPower(cast.power, cast.options);
			break;
		case SpellAim::AtObject:
			cast.book->doSpecialPowerAtObject(cast.power, cast.target, cast.options);
			break;
		case SpellAim::AtLocation:
			cast.book->doSpecialPowerAtLocation(cast.power, &cast.point, INVALID_ANGLE, cast.options);
			break;
		case SpellAim::MissingOwnObject:
		case SpellAim::Unknown:
			break;
	}
}

std::string describeSpellCheck(const SpellCast& cast, UnsignedInt frame, bool allowed, const char* refusal)
{
	if (!cast.book)
		return "check=no-book detail=-";
	if (!cast.power)
		return "check=unknown-power detail=-";
	if (!cast.module)
		return "check=no-module detail=-";

	const UnsignedInt readyFrame = cast.module->getReadyFrame();
	const char* check = "none";
	if (cast.aim == SpellAim::MissingOwnObject)
		check = "own-target-missing";
	else if (cast.aim == SpellAim::Unknown)
		check = "unknown-argument";
	else if (!allowed)
		check = refusal ? refusal : "unnamed";
	else if (readyFrame > frame)
		check = "recharging";

	char line[512];
	std::snprintf(line, sizeof(line),
		"check=%s detail=ready=%u,frame=%u,percent=%.4f,rank=%d,required_rank=%d,button=%s,options=0x%x,type=%d,target=%s,point=%.1f/%.1f",
		check, readyFrame, frame, cast.module->getPercentReady(),
		cast.book->getExperienceTracker()->getRank(), cast.module->getRequiredRank(),
		cast.button ? cast.button->getName().str() : "none", cast.options,
		static_cast<Int>(cast.power->getSpecialPowerType()),
		cast.target ? cast.target->getTemplate()->getName().str() : "none",
		cast.point.x, cast.point.y);
	return line;
}

void registerRetailSpellReasonTestCommands()
{
	registerAction("spell-reason", spellReasonCommand);
}
}
