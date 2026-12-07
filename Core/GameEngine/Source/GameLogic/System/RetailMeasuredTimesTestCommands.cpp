#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"

#if !RTS_GENERALS
namespace
{
struct ActiveBuild
{
	std::string name;
	UnsignedInt orderFrame = 0;
	UnsignedInt startFrame = 0;
	UnsignedInt reach100Frame = 0;
	Int cost = 0;
	bool isUpgrade = false;
	const UpgradeTemplate* upgradeTemplate = nullptr;
};

struct CompletedRecord
{
	UnsignedInt orderFrame = 0;
	UnsignedInt startFrame = 0;
	UnsignedInt completeFrame = 0;
	Int cost = 0;
};

using ProductionKey = std::tuple<ObjectID, int, UnsignedInt, std::string>;

bool s_watching = false;
std::string s_sceneId;
Int s_playerIndex = -1;
std::map<ObjectID, ActiveBuild> s_constructing;
std::map<ProductionKey, ActiveBuild> s_producing;
std::map<std::string, CompletedRecord> s_completedStructures;
std::map<std::string, CompletedRecord> s_completedUnits;
std::map<std::string, CompletedRecord> s_completedUpgrades;

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

void clearState()
{
	s_watching = false;
	s_sceneId.clear();
	s_playerIndex = -1;
	s_constructing.clear();
	s_producing.clear();
	s_completedStructures.clear();
	s_completedUnits.clear();
	s_completedUpgrades.clear();
}

void watchCommand(const RetailTestCommands::Context& ctx)
{
	clearState();
	if (!ctx.player)
		return;
	s_watching = true;
	s_playerIndex = ctx.player->getPlayerIndex();
	s_sceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "scene";
}

void reportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_sceneId;
	Player* player = ctx.player ? ctx.player : (ThePlayerList && s_playerIndex >= 0 ? ThePlayerList->getNthPlayer(s_playerIndex) : nullptr);

	std::set<std::string> presentUpgrades;
	if (player && TheUpgradeCenter && TheGameLogic)
	{
		const std::vector<AsciiString> allNames = TheUpgradeCenter->getUpgradeNames();
		for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || obj->getControllingPlayer() != player)
				continue;
			if (!obj->isKindOf(KINDOF_STRUCTURE))
				continue;
			for (const AsciiString& uname : allNames)
			{
				const UpgradeTemplate* tmpl = TheUpgradeCenter->findUpgrade(uname);
				if (tmpl && obj->hasUpgrade(tmpl))
					presentUpgrades.insert(uname.str());
			}
		}
	}

	if (path)
	{
		FILE* out = std::fopen(path, "a");
		if (out)
		{
			for (const auto& [name, rec] : s_completedStructures)
			{
				const UnsignedInt dur = rec.completeFrame >= rec.startFrame ? rec.completeFrame - rec.startFrame : 0;
				std::fprintf(out, "%s\tstructure\t%s\tbuild_time\t%u\n", sid.c_str(), name.c_str(), dur);
				std::fprintf(out, "%s\tstructure\t%s\tcost\t%d\n", sid.c_str(), name.c_str(), rec.cost);
			}
			for (const auto& [name, rec] : s_completedUnits)
			{
				const UnsignedInt dur = rec.completeFrame >= rec.startFrame ? rec.completeFrame - rec.startFrame : 0;
				std::fprintf(out, "%s\tunit\t%s\tbuild_time\t%u\n", sid.c_str(), name.c_str(), dur);
				std::fprintf(out, "%s\tunit\t%s\tcost\t%d\n", sid.c_str(), name.c_str(), rec.cost);
			}
			for (const auto& [name, rec] : s_completedUpgrades)
			{
				const UnsignedInt dur = rec.completeFrame >= rec.startFrame ? rec.completeFrame - rec.startFrame : 0;
				std::fprintf(out, "%s\tfortress\t%s\tbuild_time\t%u\n", sid.c_str(), name.c_str(), dur);
				std::fprintf(out, "%s\tfortress\t%s\tcost\t%d\n", sid.c_str(), name.c_str(), rec.cost);
			}
			for (const std::string& uname : presentUpgrades)
				std::fprintf(out, "%s\tfortress\t%s\tpresent\t1\n", sid.c_str(), uname.c_str());
			std::fflush(out);
			std::fclose(out);
		}
	}

	std::fprintf(stderr, "TEST measured-complete %s structures=%zu units=%zu upgrades=%zu present=%zu\n",
		sid.c_str(), s_completedStructures.size(), s_completedUnits.size(), s_completedUpgrades.size(), presentUpgrades.size());
	std::fflush(stderr);
}
}
#endif

namespace RetailTestCommands
{
void resetMeasuredTimesWatch()
{
#if !RTS_GENERALS
	clearState();
#endif
}

void runMeasuredTimesWatch(unsigned int frame)
{
#if !RTS_GENERALS
	if (!s_watching || !TheGameLogic || !ThePlayerList || s_playerIndex < 0)
		return;
	Player* player = ThePlayerList->getNthPlayer(s_playerIndex);
	if (!player)
		return;

	std::set<ProductionKey> seenProducing;

	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != player)
			continue;
		const ObjectID oid = obj->getID();

		if (obj->getStatusBits().test(OBJECT_STATUS_UNDER_CONSTRUCTION))
		{
			auto it = s_constructing.find(oid);
			if (it == s_constructing.end())
			{
				const ThingTemplate* tmpl = obj->getTemplate();
				ActiveBuild rec;
				rec.name = tmpl ? tmpl->getName().str() : "";
				rec.orderFrame = frame;
				rec.startFrame = obj->getConstructionPercent() > 0.0f ? frame : 0;
				rec.cost = tmpl ? tmpl->calcCostToBuild(player) : 0;
				s_constructing.emplace(oid, std::move(rec));
			}
			else if (it->second.startFrame == 0 && obj->getConstructionPercent() > 0.0f)
			{
				it->second.startFrame = frame > 0 ? frame - 1 : frame;
			}
		}
		else
		{
			const auto it = s_constructing.find(oid);
			if (it != s_constructing.end())
			{
				const UnsignedInt effectiveStart = it->second.startFrame ? it->second.startFrame : it->second.orderFrame;
				CompletedRecord done{it->second.orderFrame, effectiveStart, frame, it->second.cost};
				s_completedStructures.emplace(it->second.name, done);
				s_constructing.erase(it);
			}
		}

		const ProductionUpdateInterface* prod = obj->getProductionUpdateInterface();
		if (!prod)
			continue;
		const ProductionEntry* first = prod->firstProduction();
		for (const ProductionEntry* entry = first; entry; entry = prod->nextProduction(entry))
		{
			std::string itemName;
			Int itemCost = 0;
			bool isUpgrade = false;
			const UpgradeTemplate* upg = nullptr;
			if (entry->getProductionType() == PRODUCTION_UNIT && entry->getProductionObject())
			{
				const ThingTemplate* tmpl = entry->getProductionObject();
				itemName = tmpl->getName().str();
				itemCost = tmpl->calcCostToBuild(player);
			}
			else if (entry->getProductionType() == PRODUCTION_UPGRADE && entry->getProductionUpgrade())
			{
				upg = entry->getProductionUpgrade();
				itemName = upg->getUpgradeName().str();
				itemCost = upg->calcCostToBuild(player);
				isUpgrade = true;
			}
			if (itemName.empty())
				continue;

			const UnsignedInt pid = isUpgrade ? 0u : static_cast<UnsignedInt>(entry->getProductionID());
			const ProductionKey key{oid, static_cast<int>(entry->getProductionType()), pid, itemName};
			seenProducing.insert(key);
			auto it = s_producing.find(key);
			if (it == s_producing.end())
			{
				ActiveBuild rec;
				rec.name = itemName;
				rec.orderFrame = frame;
				rec.startFrame = (entry == first) ? frame : 0;
				rec.reach100Frame = (!isUpgrade && entry->getPercentComplete() >= 100.0f) ? frame : 0;
				rec.cost = itemCost;
				rec.isUpgrade = isUpgrade;
				rec.upgradeTemplate = upg;
				s_producing.emplace(key, std::move(rec));
			}
			else
			{
				if (it->second.startFrame == 0 && entry == first)
					it->second.startFrame = frame;
				if (!isUpgrade && it->second.reach100Frame == 0 && entry->getPercentComplete() >= 100.0f)
					it->second.reach100Frame = frame;
			}
		}
	}

	for (auto it = s_producing.begin(); it != s_producing.end();)
	{
		if (seenProducing.find(it->first) != seenProducing.end())
		{
			++it;
			continue;
		}
		const ActiveBuild& rec = it->second;
		const UnsignedInt effectiveStart = rec.startFrame ? rec.startFrame : rec.orderFrame;
		const UnsignedInt effectiveEnd = (!rec.isUpgrade && rec.reach100Frame) ? rec.reach100Frame : frame;
		const CompletedRecord done{rec.orderFrame, effectiveStart, effectiveEnd, rec.cost};
		if (rec.isUpgrade)
		{
			Object* producer = TheGameLogic->findObjectByID(std::get<0>(it->first));
			const bool hasIt = (producer && rec.upgradeTemplate && producer->hasUpgrade(rec.upgradeTemplate)) ||
				(rec.upgradeTemplate && player->hasUpgradeComplete(rec.upgradeTemplate));
			if (hasIt)
				s_completedUpgrades.emplace(rec.name, done);
		}
		else
		{
			s_completedUnits.emplace(rec.name, done);
		}
		it = s_producing.erase(it);
	}
#else
	(void)frame;
#endif
}

void registerRetailMeasuredTimesTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-complete-watch", watchCommand);
	registerAction("measured-complete", reportCommand);
#endif
}
}
