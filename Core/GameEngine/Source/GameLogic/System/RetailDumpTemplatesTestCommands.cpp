#include "PreRTS.h"
#include "Common/NameKeyGenerator.h"
#include "Common/RetailFileLayers.h"
#include "Common/RotwkDuration.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/ActiveBody.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#if !RTS_GENERALS
namespace
{
bool isWildcard(std::string_view value)
{
	return value.empty() || value == "-" || value == "*";
}

const ActiveBodyModuleData* findActiveBodyData(const ThingTemplate& tmpl)
{
	const ModuleInfo& modules = tmpl.getBehaviorModuleInfo();
	const Int count = modules.getCount();
	for (Int i = 0; i < count; ++i)
	{
		if (const auto* body = dynamic_cast<const ActiveBodyModuleData*>(modules.getNthData(i)))
			return body;
	}
	return nullptr;
}

void dumpTemplates(const RetailTestCommands::Context& ctx)
{
	const char* path = ctx.argument;
	if (!path || !*path || std::string_view(path) == "-")
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates missing path\n", ctx.frame);
		std::fflush(stderr);
		return;
	}
	if (!TheThingFactory || !TheWeaponStore || !TheArmorStore || !TheNameKeyGenerator)
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates stores unavailable\n", ctx.frame);
		std::fflush(stderr);
		return;
	}

	std::string sideFilter;
	if (!isWildcard(ctx.playerName))
		sideFilter = std::string(ctx.playerName);
	else if (ctx.targetName && !isWildcard(ctx.targetName))
		sideFilter = ctx.targetName;

	FILE* out = std::fopen(path, "w");
	if (!out)
	{
		std::fprintf(stderr, "TEST frame %u: dump-templates cannot open %s\n", ctx.frame, path);
		std::fflush(stderr);
		return;
	}

	std::map<const ArmorTemplate*, std::string> armorNames;
	std::map<std::string, const ArmorTemplate*> allArmorsByName;
	for (const auto& entry : TheArmorStore->getArmorTemplates())
	{
		const AsciiString name = TheNameKeyGenerator->keyToName(entry.first);
		if (name.isEmpty())
			continue;
		const std::string nameStr(name.str());
		armorNames[&entry.second] = nameStr;
		allArmorsByName[nameStr] = &entry.second;
	}

	std::vector<const ThingTemplate*> templates;
	for (const ThingTemplate* base = TheThingFactory->firstTemplate(); base; base = base->friend_getNextTemplate())
	{
		const auto* tmpl = static_cast<const ThingTemplate*>(base->getFinalOverride());
		if (!tmpl || tmpl->getName().isEmpty())
			continue;
		if (!sideFilter.empty() && std::string_view(tmpl->getDefaultOwningSide().str()) != sideFilter)
			continue;
		templates.push_back(tmpl);
	}
	std::sort(templates.begin(), templates.end(), [](const ThingTemplate* a, const ThingTemplate* b)
	{
		return std::strcmp(a->getName().str(), b->getName().str()) < 0;
	});

	std::fprintf(out, "kind\tkey\tfield\tvalue\n");

	std::map<std::string, const WeaponTemplate*> usedWeapons;
	std::map<std::string, const ArmorTemplate*> usedArmors;
	std::size_t objectRows = 0;
	std::size_t armorSetRows = 0;
	std::size_t weaponSetRows = 0;

	for (const ThingTemplate* tmpl : templates)
	{
		const char* name = tmpl->getName().str();
		std::fprintf(out, "object\t%s\tcost\t%d\n", name, tmpl->friend_getBuildCost());
		std::fprintf(out, "object\t%s\tbuild_time\t%g\n", name, static_cast<double>(tmpl->friend_getBuildTime()));
		std::fprintf(out, "object\t%s\tvision\t%g\n", name, static_cast<double>(tmpl->friend_calcVisionRange()));
		std::fprintf(out, "object\t%s\tshroud\t%g\n", name, static_cast<double>(tmpl->friend_calcShroudClearingRange()));
		std::fprintf(out, "object\t%s\tcommand_set\t%s\n", name, tmpl->friend_getCommandSetString().str());
		std::fprintf(out, "object\t%s\tcommand_points\t%d\n", name, tmpl->getRotWKObjectData().commandPoints);
		std::fprintf(out, "object\t%s\tbounty\t%d\n", name, tmpl->getRotWKObjectData().bountyValue);
		std::fprintf(out, "object\t%s\tbuildable\t%d\n", name, static_cast<Int>(tmpl->getBuildable()));
		objectRows += 8;

		if (const ActiveBodyModuleData* body = findActiveBodyData(*tmpl))
		{
			std::fprintf(out, "object\t%s\tmax_health\t%g\n", name, static_cast<double>(body->m_maxHealth));
			++objectRows;
		}

		const ArmorTemplateSetVector& armorSets = tmpl->getArmorTemplateSets();
		for (std::size_t k = 0; k < armorSets.size(); ++k)
		{
			const ArmorTemplate* armor = armorSets[k].getArmorTemplate();
			if (!armor)
				continue;
			const auto it = armorNames.find(armor);
			if (it == armorNames.end())
				continue;
			std::fprintf(out, "armorset\t%s\tset%zu\t%s\n", name, k, it->second.c_str());
			++armorSetRows;
			usedArmors[it->second] = armor;
		}

		const WeaponTemplateSetVector& weaponSets = tmpl->getWeaponTemplateSets();
		for (std::size_t k = 0; k < weaponSets.size(); ++k)
		{
			for (Int j = PRIMARY_WEAPON; j <= TERTIARY_WEAPON; ++j)
			{
				const WeaponTemplate* weapon = weaponSets[k].getNth(static_cast<WeaponSlotType>(j));
				if (!weapon || weapon->getName().isEmpty())
					continue;
				const char* weaponName = weapon->getName().str();
				std::fprintf(out, "weaponset\t%s\tset%zu.slot%d\t%s\n", name, k, j, weaponName);
				++weaponSetRows;
				usedWeapons[weaponName] = weapon;
			}
		}
	}

	std::map<std::string, const WeaponTemplate*> allWeaponsByName;
	if (sideFilter.empty())
	{
		for (const WeaponTemplate* weapon : TheWeaponStore->getWeaponTemplates())
		{
			if (weapon && !weapon->getName().isEmpty())
				allWeaponsByName[weapon->getName().str()] = weapon;
		}
	}
	const auto& weaponsToDump = sideFilter.empty() ? allWeaponsByName : usedWeapons;
	const Int frameScale = RetailFileLayers::enabled()
		? static_cast<Int>(LOGICFRAMES_PER_SECOND / RotwkDuration::FRAMES_PER_SECOND)
		: 1;

	std::size_t weaponRows = 0;
	for (const auto& entry : weaponsToDump)
	{
		const char* wname = entry.first.c_str();
		const WeaponTemplate* weapon = entry.second;
		std::fprintf(out, "weapon\t%s\trange\t%g\n", wname, static_cast<double>(weapon->getUnmodifiedAttackRange()));
		std::fprintf(out, "weapon\t%s\tmin_range\t%g\n", wname, static_cast<double>(weapon->getUnmodifiedMinimumAttackRange()));
		std::fprintf(out, "weapon\t%s\tclip\t%g\n", wname, static_cast<double>(weapon->getClipSize()));
		std::fprintf(out, "weapon\t%s\treload_min_frames\t%d\n", wname, weapon->getMinDelayBetweenShots());
		std::fprintf(out, "weapon\t%s\treload_max_frames\t%d\n", wname, weapon->getMaxDelayBetweenShots());
		std::fprintf(out, "weapon\t%s\tpreattack_frames\t%d\n", wname, weapon->getRawPreAttackDelay() / frameScale);
		std::fprintf(out, "weapon\t%s\tfiring_duration_frames\t%u\n", wname,
			weapon->getFiringDuration() / static_cast<UnsignedInt>(frameScale));
		weaponRows += 7;

		std::size_t damageIndex = 0;
		for (const WeaponNugget& nugget : weapon->getNuggets())
		{
			if (nugget.m_type != WEAPON_NUGGET_DAMAGE)
				continue;
			std::fprintf(out, "weapon\t%s\tdamage%zu\t%g\n", wname, damageIndex, static_cast<double>(nugget.m_damage));
			std::fprintf(out, "weapon\t%s\tradius%zu\t%g\n", wname, damageIndex, static_cast<double>(nugget.m_radius));
			weaponRows += 2;
			++damageIndex;
		}
		std::fprintf(out, "weapon\t%s\tdamage_nuggets\t%zu\n", wname, damageIndex);
		++weaponRows;
	}

	static const DamageType kSurveyDamageTypes[] = {
		DAMAGE_FORCE,
		DAMAGE_CRUSH,
		DAMAGE_SLASH,
		DAMAGE_PIERCE,
		DAMAGE_SIEGE,
		DAMAGE_STRUCTURAL,
		DAMAGE_FLAME,
		DAMAGE_HEALING,
		DAMAGE_UNRESISTABLE,
		DAMAGE_WATER,
		DAMAGE_PENALTY,
		DAMAGE_FALLING,
		DAMAGE_TOPPLING,
		DAMAGE_REFLECTED,
		DAMAGE_PASSENGER,
		DAMAGE_MAGIC,
		DAMAGE_CHOP,
		DAMAGE_HERO,
		DAMAGE_SPECIALIST,
		DAMAGE_URUK,
		DAMAGE_HERO_RANGED,
		DAMAGE_FLY_INTO,
		DAMAGE_LOGICAL_FIRE,
		DAMAGE_CAVALRY,
		DAMAGE_CAVALRY_RANGED,
		DAMAGE_POISON,
		DAMAGE_FROST,
	};

	const auto& armorsToDump = sideFilter.empty() ? allArmorsByName : usedArmors;
	std::size_t armorRows = 0;
	for (const auto& entry : armorsToDump)
	{
		const char* aname = entry.first.c_str();
		const ArmorTemplate* armor = entry.second;
		for (DamageType dt : kSurveyDamageTypes)
		{
			const char* dname = DamageTypeFlags::getNameFromSingleBit(dt);
			std::fprintf(out, "armor\t%s\t%s\t%g\n", aname, dname, static_cast<double>(armor->getDamageCoefficient(dt)));
			++armorRows;
		}
	}

	std::fclose(out);
	std::fprintf(stderr,
		"TEST frame %u: dump-templates path=%s side=%s object=%zu armorset=%zu weaponset=%zu weapon=%zu armor=%zu\n",
		ctx.frame, path, sideFilter.empty() ? "*" : sideFilter.c_str(),
		objectRows, armorSetRows, weaponSetRows, weaponRows, armorRows);
	std::fflush(stderr);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailDumpTemplatesTestCommands()
{
#if !RTS_GENERALS
	registerAction("dump-templates", dumpTemplates);
#endif
}
}
