#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/Handicap.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/CreateAHeroSystem.h"
#include "GameLogic/Module/CostModifierUpgrade.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailSkirmishSpending.h"

namespace
{
struct CostSource
{
	const CostModifierUpgradeModuleData* data;
	std::string object;
	std::string module;
	std::size_t count;
};

struct CostSourceSearch
{
	const ThingTemplate* type;
	std::vector<CostSource> sources;
};

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void collectCostSources(Object* object, void* context)
{
	if (object->isDestroyed() || object->isEffectivelyDead() ||
		object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || object->testStatus(OBJECT_STATUS_SOLD))
		return;

	static const NameKeyType key = NAMEKEY("CostModifierUpgrade");
	CostSourceSearch& search = *static_cast<CostSourceSearch*>(context);
	for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() != key)
			continue;
		const auto* data = static_cast<const CostModifierUpgrade*>(*module)->activeRetailData();
		if (!data || data->m_retailSlaughter || data->m_retailUpgradeDiscount ||
			!data->m_retailFilter.matchesTemplate(*search.type))
			continue;
		const auto found = std::find_if(search.sources.begin(), search.sources.end(),
			[data](const CostSource& source) { return source.data == data; });
		if (found != search.sources.end())
		{
			++found->count;
			continue;
		}
		search.sources.push_back({data, object->getTemplate()->getName().str(),
			KEYNAME((*module)->getModuleTagNameKey()).str(), 1});
	}
}

std::string describeCostSources(const Player& player, const ThingTemplate& type)
{
	CostSourceSearch search{&type, {}};
	player.iterateObjects(collectCostSources, &search);
	std::string out;
	for (const CostSource& source : search.sources)
	{
		const auto& table = source.data->m_retailPercentages;
		const Real change = table[std::min(source.count, table.size()) - 1];
		char entry[256];
		std::snprintf(entry, sizeof(entry), "%s%s:%s:%u:%g%%", out.empty() ? "" : ",", source.object.c_str(),
			source.module.c_str(), static_cast<unsigned>(source.count), change * 100.0f);
		out += entry;
	}
	return out.empty() ? std::string("-") : out;
}

KindOfMaskType kindOfMask(const ThingTemplate& type)
{
	KindOfMaskType mask;
	for (Int kind = 0; kind < KINDOF_COUNT; ++kind)
	{
		if (type.isKindOf(static_cast<KindOfType>(kind)))
			mask.set(kind);
	}
	return mask;
}

const ThingTemplate* costedTemplate(const char* name)
{
	if (const ThingTemplate* type = TheThingFactory->findTemplate(name, FALSE))
		return type;
	const CommandButton* button = TheControlBar ? TheControlBar->findCommandButton(name) : nullptr;
	if (!button)
		return nullptr;
	const ThingTemplate* type = button->getThingTemplate();
	return type;
}

void costFactorsCommand(const RetailTestCommands::Context& ctx)
{
	const ThingTemplate* type = costedTemplate(ctx.targetName);
	if (!ctx.player || !type)
	{
		std::fprintf(stderr, "TEST frame %u: no cost-factors for %s\n", ctx.frame, ctx.targetName);
		return;
	}

	Player& player = *ctx.player;
	Real baseCost = type->friend_getBuildCost();
	if (const auto* hero = CreateAHeroSystem::getTemplateSelection(&player, type))
		baseCost += CreateAHeroSystem::selectionPowerCost(*hero);

	char line[1024];
	std::snprintf(line, sizeof(line),
		"template=%s ini=%g name=%g%% kindof=%g retail=%g sources=%s handicap=%g brutal=%g total=%d",
		type->getName().str(), baseCost,
		player.getProductionCostChangePercent(type->getName()) * 100.0f,
		player.getProductionCostChangeBasedOnKindOf(kindOfMask(*type)),
		CostModifierUpgrade::retailBuildFactor(player, *type),
		describeCostSources(player, *type).c_str(),
		player.getHandicap()->getHandicap(Handicap::BUILDCOST, type),
		RetailSkirmishSpending::brutalFactor(player, FALSE),
		type->calcCostToBuild(&player));
	std::fprintf(stderr, "TEST cost-factors %s\n", line);

	const std::string argument = ctx.argument ? ctx.argument : "";
	const std::size_t at = argument.find('@');
	const char* path = measuredRowsPath();
	if (at == std::string::npos || !path)
		return;
	if (FILE* out = std::fopen(path, "a"))
	{
		std::fprintf(out, "%s\tinterface\t%s\tcost_factors\t%s\n", argument.substr(0, at).c_str(),
			argument.substr(at + 1).c_str(), line);
		std::fclose(out);
	}
}
}

namespace RetailTestCommands
{
void registerRetailCostFactorTestCommands()
{
	registerAction("cost-factors", costFactorsCommand);
}
}
