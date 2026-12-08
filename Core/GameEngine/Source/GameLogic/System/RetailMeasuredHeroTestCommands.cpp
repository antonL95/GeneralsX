#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#include "Common/ActionManager.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#if !RTS_GENERALS
namespace
{
struct SpellbookRecord
{
	std::string power;
	std::string result;
	UnsignedInt cooldown = 0;
	std::string reason;
};

struct CooldownRecord
{
	std::string hero;
	std::string button;
	UnsignedInt cooldown = 0;
};

std::string s_spellbookSceneId;
Int s_spellbookPlayerIndex = -1;
std::vector<SpellbookRecord> s_spellbookRecords;

std::string s_cooldownSceneId;
Int s_cooldownPlayerIndex = -1;
std::vector<CooldownRecord> s_cooldownRecords;

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void clearHeroState()
{
	s_spellbookSceneId.clear();
	s_spellbookPlayerIndex = -1;
	s_spellbookRecords.clear();
	s_cooldownSceneId.clear();
	s_cooldownPlayerIndex = -1;
	s_cooldownRecords.clear();
}

const CommandButton* findButtonOnObject(const Object* obj, const char* buttonName)
{
	if (!obj || !buttonName || !*buttonName || !TheControlBar)
		return nullptr;
	const CommandSet* set = TheControlBar->findCommandSet(obj->getCommandSetString());
	for (Int slot = 0; set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* btn = set->getCommandButton(slot);
		if (btn && btn->getName().compareNoCase(buttonName) == 0)
			return btn;
	}
	return TheControlBar->findCommandButton(buttonName);
}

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

bool parseXY(const char* text, Coord3D& out)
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

void levelsReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path || !TheGameLogic || !ctx.player)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : "levels";
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;

	std::set<std::string> seen;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player || !obj->getTemplate())
			continue;
		const std::string tmpl = obj->getTemplate()->getName().str();
		if (!seen.insert(tmpl).second)
			continue;
		const ExperienceTracker* xp = obj->getExperienceTracker();
		const BodyModuleInterface* body = obj->getBodyModule();
		const Int rank = xp ? xp->getRank() : 1;
		const Real retailXp = xp ? xp->getRetailExperience() : 0.0f;
		const Real maxHealth = body ? body->getMaxHealth() : 0.0f;
		std::fprintf(out, "%s\tlevels\t%s\tlevel_display\t%d\n", sid.c_str(), tmpl.c_str(), rank);
		std::fprintf(out, "%s\tlevels\t%s\txp\t%.4f\n", sid.c_str(), tmpl.c_str(), retailXp);
		std::fprintf(out, "%s\tlevels\t%s\tmaxhealth\t%.4f\n", sid.c_str(), tmpl.c_str(), maxHealth);
	}
	std::fclose(out);
}

void spellbookWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_spellbookSceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "spellbook";
	s_spellbookPlayerIndex = ctx.player ? ctx.player->getPlayerIndex() : -1;
	s_spellbookRecords.clear();
}

void spellbookCastCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.targetName || !*ctx.targetName || !TheSpecialPowerStore)
		return;
	SpellbookRecord rec;
	rec.power = ctx.targetName;
	Object* book = ctx.player->getRetailSpellBook();
	const SpecialPowerTemplate* power = TheSpecialPowerStore->findSpecialPowerTemplate(ctx.targetName);
	SpecialPowerModuleInterface* mod = (book && power) ? book->getSpecialPowerModule(power) : nullptr;
	if (!book || !power || !mod)
	{
		rec.result = "rejected";
		rec.reason = "retail rejected the special power or its target";
		s_spellbookRecords.push_back(std::move(rec));
		return;
	}

	const CommandButton* btn = findSpellButton(book, power);
	const UnsignedInt options = btn ? btn->getOptions() : 0;
	const UnsignedInt readyBefore = mod->getReadyFrame();
	const std::string arg = ctx.argument ? ctx.argument : "";

	if (readyBefore > ctx.frame)
	{
		rec.result = "rejected";
		rec.reason = "special power is recharging";
		s_spellbookRecords.push_back(std::move(rec));
		return;
	}

	Bool allowed = FALSE;
	if (arg == "none" || arg.empty())
	{
		Coord3D origin = *book->getPosition();
		allowed = btn ? btn->canCastRetailSpell(book, nullptr, &origin) :
			(TheActionManager && TheActionManager->canDoSpecialPower(book, power, CMD_FROM_PLAYER, options));
		if (allowed)
			book->doSpecialPower(power, options);
	}
	else if (arg.rfind("own:", 0) == 0)
	{
		Object* ownObj = findLivingByTemplate(ctx.player, arg.c_str() + 4);
		if (!ownObj)
		{
			rec.result = "rejected";
			rec.reason = "no required object within the special power radius";
			s_spellbookRecords.push_back(std::move(rec));
			return;
		}
		Coord3D pt = *ownObj->getPosition();
		if (BitIsSet(options, COMMAND_OPTION_NEED_OBJECT_TARGET))
		{
			allowed = btn ? btn->canCastRetailSpell(book, ownObj, &pt) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtObject(book, ownObj, CMD_FROM_PLAYER, power, options));
			if (allowed)
				book->doSpecialPowerAtObject(power, ownObj, options);
		}
		else
		{
			allowed = btn ? btn->canCastRetailSpell(book, nullptr, &pt) :
				(TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(book, &pt, CMD_FROM_PLAYER, power, nullptr, options));
			if (allowed)
				book->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
		}
	}
	else if (arg.rfind("pos:", 0) == 0)
	{
		Coord3D pt = {150.0f, 1230.0f, 0.0f};
		parseXY(arg.c_str() + 4, pt);
		allowed = btn ? btn->canCastRetailSpell(book, nullptr, &pt) :
			(TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(book, &pt, CMD_FROM_PLAYER, power, nullptr, options));
		if (allowed)
			book->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
	}

	const UnsignedInt readyAfter = mod->getReadyFrame();
	if (allowed && (readyAfter > readyBefore || readyAfter > ctx.frame))
	{
		rec.result = "ok";
		rec.cooldown = readyAfter > ctx.frame ? readyAfter - ctx.frame : 0;
	}
	else if (allowed)
	{
		rec.result = "ok";
		rec.cooldown = 0;
	}
	else
	{
		rec.result = "rejected";
		rec.reason = "retail rejected the special power or its target";
	}
	s_spellbookRecords.push_back(std::move(rec));
}

void spellbookReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_spellbookSceneId;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	for (const auto& rec : s_spellbookRecords)
	{
		std::fprintf(out, "%s\tspellbook\t%s\tresult\t%s\n", sid.c_str(), rec.power.c_str(), rec.result.c_str());
		if (rec.result == "ok")
			std::fprintf(out, "%s\tspellbook\t%s\tcooldown\t%u\n", sid.c_str(), rec.power.c_str(), rec.cooldown);
		else if (!rec.reason.empty())
			std::fprintf(out, "%s\tspellbook\t%s\trejection_reason\t%s\n", sid.c_str(), rec.power.c_str(), rec.reason.c_str());
	}
	std::fclose(out);
}

void cooldownWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_cooldownSceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "cooldowns";
	s_cooldownPlayerIndex = ctx.player ? ctx.player->getPlayerIndex() : -1;
	s_cooldownRecords.clear();
}

void cooldownPressCommand(const RetailTestCommands::Context& ctx)
{
	if (!ctx.player || !ctx.targetName || !*ctx.targetName || !ctx.argument || !*ctx.argument)
		return;
	std::string rawArg = ctx.argument;
	std::string buttonName = rawArg;
	std::string worldSpec;
	const std::size_t atPos = rawArg.find("@world:");
	if (atPos != std::string::npos)
	{
		buttonName = rawArg.substr(0, atPos);
		worldSpec = rawArg.substr(atPos + 7);
	}

	CooldownRecord rec;
	rec.hero = ctx.targetName;
	rec.button = buttonName;
	rec.cooldown = 0;

	Object* hero = findLivingByTemplate(ctx.player, ctx.targetName);
	if (!hero)
	{
		s_cooldownRecords.push_back(std::move(rec));
		return;
	}

	const CommandButton* btn = findButtonOnObject(hero, buttonName.c_str());
	const SpecialPowerTemplate* power = btn ? btn->getSpecialPowerTemplate() : nullptr;
	SpecialPowerModuleInterface* mod = power ? hero->getSpecialPowerModule(power) : nullptr;
	if (!btn || !power || !mod)
	{
		s_cooldownRecords.push_back(std::move(rec));
		return;
	}

	const UnsignedInt options = btn->getOptions();
	if (!worldSpec.empty() || BitIsSet(options, NEED_TARGET_POS))
	{
		Coord3D pt = *hero->getPosition();
		if (!worldSpec.empty())
			parseXY(worldSpec.c_str(), pt);
		else
		{
			pt.x += 30.0f;
			if (TheTerrainLogic)
				pt.z = TheTerrainLogic->getGroundHeight(pt.x, pt.y);
		}
		if (TheActionManager && TheActionManager->canDoSpecialPowerAtLocation(hero, &pt, CMD_FROM_PLAYER, power, nullptr, options))
			hero->doSpecialPowerAtLocation(power, &pt, INVALID_ANGLE, options);
	}
	else if (BitIsSet(options, COMMAND_OPTION_NEED_OBJECT_TARGET))
	{
		if (TheActionManager && TheActionManager->canDoSpecialPowerAtObject(hero, hero, CMD_FROM_PLAYER, power, options))
			hero->doSpecialPowerAtObject(power, hero, options);
	}
	else
	{
		if (TheActionManager && TheActionManager->canDoSpecialPower(hero, power, CMD_FROM_PLAYER, options))
			hero->doSpecialPower(power, options);
	}

	const UnsignedInt readyAfter = mod->getReadyFrame();
	rec.cooldown = readyAfter > ctx.frame ? readyAfter - ctx.frame : 0;
	s_cooldownRecords.push_back(std::move(rec));
}

void cooldownReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	if (!path)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_cooldownSceneId;
	FILE* out = std::fopen(path, "a");
	if (!out)
		return;
	for (const auto& rec : s_cooldownRecords)
	{
		std::fprintf(out, "%s\tcooldowns\t%s:%s\tcooldown\t%u\n",
			sid.c_str(), rec.hero.c_str(), rec.button.c_str(), rec.cooldown);
	}
	std::fclose(out);
}
}
#endif

namespace RetailTestCommands
{
void resetMeasuredHeroWatch()
{
#if !RTS_GENERALS
	clearHeroState();
#endif
}

void registerRetailMeasuredHeroTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-levels", levelsReportCommand);
	registerAction("measured-spellbook-watch", spellbookWatchCommand);
	registerAction("measured-spellbook-cast", spellbookCastCommand);
	registerAction("measured-spellbook-report", spellbookReportCommand);
	registerAction("measured-cooldown-watch", cooldownWatchCommand);
	registerAction("measured-cooldown-press", cooldownPressCommand);
	registerAction("measured-cooldown-report", cooldownReportCommand);
#endif
}
}
