#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>

#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/ThingTemplate.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"

#if !RTS_GENERALS
namespace
{
const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void emitObjectButtons(FILE* out, const std::string& sid, Object* obj, UnsignedInt frame)
{
	if (!obj || !obj->getTemplate() || !TheControlBar)
		return;
	const CommandSet* set = TheControlBar->findCommandSet(obj->getCommandSetString());
	if (!set)
		return;
	const std::string tmpl = obj->getTemplate()->getName().str();
	for (Int slot = 0; slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* btn = set->getCommandButton(slot);
		if (!btn)
			continue;
		const CommandAvailability avail = TheControlBar->queryRetailCommandAvailability(btn, obj);
		if (avail == COMMAND_HIDDEN)
			continue;
		if (btn->hasRotwkOption(CommandButtonRules::ROTWK_HIDE_WHILE_DISABLED) &&
			(avail == COMMAND_RESTRICTED || avail == COMMAND_CANT_AFFORD))
			continue;
		const char* enabledStr = (avail == COMMAND_AVAILABLE || avail == COMMAND_ACTIVE || avail == COMMAND_PASSIVE)
			? "enabled" : "disabled";
		const Int oneBasedSlot = slot + 1;
		const std::string cmdName = btn->getName().str();
		const std::string key = tmpl + ":" + cmdName;
		const SpecialPowerTemplate* power = btn->getSpecialPowerTemplate();
		if (!power && btn->getCommandType() == GUI_COMMAND_SPECIAL_POWER_TOGGLE)
		{
			const CommandButton* effective = btn->resolveRetailToggleButton(obj);
			if (effective)
				power = effective->getSpecialPowerTemplate();
		}
		const SpecialPowerModuleInterface* mod = power ? obj->getSpecialPowerModule(power) : nullptr;
		if (out)
		{
			std::fprintf(out, "%s\tbuttons\t%s\tslot\t%d\n", sid.c_str(), key.c_str(), oneBasedSlot);
			std::fprintf(out, "%s\tbuttons\t%s\tcommand\t%s\n", sid.c_str(), key.c_str(), cmdName.c_str());
			std::fprintf(out, "%s\tbuttons\t%s\tenabled\t%s\n", sid.c_str(), key.c_str(), enabledStr);
			if (mod)
			{
				const UnsignedInt readyFrame = mod->getReadyFrame();
				const UnsignedInt cooldownFrames = readyFrame > frame ? readyFrame - frame : 0;
				std::fprintf(out, "%s\tbuttons\t%s\tready_frame\t%u\n", sid.c_str(), key.c_str(), readyFrame);
				std::fprintf(out, "%s\tbuttons\t%s\tcooldown_frames\t%u\n", sid.c_str(), key.c_str(), cooldownFrames);
			}
		}
		else
		{
			if (mod)
			{
				const UnsignedInt readyFrame = mod->getReadyFrame();
				const UnsignedInt cooldownFrames = readyFrame > frame ? readyFrame - frame : 0;
				std::printf("TEST %s\tBUTTON %d %s 0 0 %s ready_frame=%u cooldown_frames=%u\n",
					tmpl.c_str(), oneBasedSlot, cmdName.c_str(), enabledStr, readyFrame, cooldownFrames);
			}
			else
			{
				std::printf("TEST %s\tBUTTON %d %s 0 0 %s\n",
					tmpl.c_str(), oneBasedSlot, cmdName.c_str(), enabledStr);
			}
		}
	}
}

void buttonsReportCommand(const RetailTestCommands::Context& ctx)
{
	if (!TheGameLogic || !TheControlBar || !ctx.player)
		return;
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : "buttons";
	const char* path = measuredRowsPath();
	FILE* out = path ? std::fopen(path, "a") : nullptr;
	const bool filterTarget = ctx.targetName && *ctx.targetName && std::strcmp(ctx.targetName, "-") != 0;

	std::set<std::string> seen;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player || !obj->getTemplate())
			continue;
		const std::string tmpl = obj->getTemplate()->getName().str();
		if (filterTarget && obj->getTemplate()->getName().compareNoCase(ctx.targetName) != 0)
			continue;
		if (!seen.insert(tmpl).second)
			continue;
		emitObjectButtons(out, sid, obj, ctx.frame);
	}
	if (out)
		std::fclose(out);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMeasuredButtonsTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-buttons", buttonsReportCommand);
#endif
}
}
