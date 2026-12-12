#include "PreRTS.h"

#include <algorithm>

#include "Common/INIAudit.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameLogic/Module/CostModifierUpgrade.h"
#include "GameLogic/Object.h"
#include "Common/RetailRegistryDump.h"

namespace
{
const CostModifierUpgradeModuleData* activeRetailModifier(const BehaviorModule* module)
{
	static const NameKeyType key = NAMEKEY("CostModifierUpgrade");
	if (module->getModuleNameKey() != key)
		return nullptr;

	return static_cast<const CostModifierUpgrade*>(module)->activeRetailData();
}

struct Discount
{
	const CostModifierUpgradeModuleData* data;
	std::size_t count;

	Real change() const
	{
		const auto& table = data->m_retailPercentages;
		return table[std::min(count, table.size()) - 1];
	}
};

template<typename Visit>
void visitActiveRetailModifiers(const Player& player, Visit visit)
{
	player.iterateObjects([](Object* object, void* context)
	{
		if (object->isDestroyed() || object->isEffectivelyDead() ||
			object->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || object->testStatus(OBJECT_STATUS_SOLD))
			return;
		for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
		{
			if (const auto* data = activeRetailModifier(*module))
				(*static_cast<Visit*>(context))(*data);
		}
	}, &visit);
}

template<typename Matches>
std::vector<Discount> collectDiscounts(const Player& player, Matches matches)
{
	std::vector<Discount> discounts;
	visitActiveRetailModifiers(player, [&](const CostModifierUpgradeModuleData& data)
	{
		if (!matches(data))
			return;
		const auto found = std::find_if(discounts.begin(), discounts.end(),
			[&data](const Discount& entry) { return entry.data == &data; });
		if (found == discounts.end())
			discounts.push_back({&data, 1});
		else
			++found->count;
	});
	return discounts;
}

Real costFactor(const std::vector<Discount>& discounts)
{
	Real factor = 1.0f;
	for (const Discount& discount : discounts)
		factor *= std::max(0.0f, 1.0f + discount.change());
	return factor;
}
}

void CostModifierUpgradeModuleData::addRetailFields(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "StartsActive", INI::parseBool, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailStartsActive) },
		{ "Slaughter", INI::parseBool, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailSlaughter) },
		{ "ObjectFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailFilter) },
		{ "LabelForPalantirString", INI::parseAsciiString, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailLabel) },
		{ "UpgradeDiscount", INI::parseBool, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailUpgradeDiscount) },
		{ "ApplyToTheseUpgrades", INI::parseAsciiStringVector, nullptr, offsetof(CostModifierUpgradeModuleData, m_retailUpgrades) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

void CostModifierUpgradeModuleData::parsePercentage(INI* ini, void* instance, void*, const void*)
{
	auto& data = *static_cast<CostModifierUpgradeModuleData*>(instance);
	INI::parsePercentToReal(ini, nullptr, &data.m_percentage, nullptr);
	data.m_retailPercentages.push_back(data.m_percentage);
}

Bool CostModifierUpgradeModuleData::usesRetailDiscount() const
{
	return (m_retailSlaughter || (!m_retailPercentages.empty() &&
		(m_retailStartsActive || m_retailUpgradeDiscount || m_retailFilter.m_rules ||
		m_retailFilter.m_includeKinds.any() || m_retailFilter.m_excludeKinds.any() ||
		!m_retailFilter.m_includeObjects.empty() || !m_retailFilter.m_excludeObjects.empty())));
}

const CostModifierUpgradeModuleData* CostModifierUpgrade::activeRetailData() const
{
	const auto* data = getCostModifierUpgradeModuleData();
	return !data->m_retailPercentages.empty() && data->usesRetailDiscount() &&
		(data->m_retailStartsActive || isAlreadyUpgraded()) ? data : nullptr;
}

Real CostModifierUpgrade::retailBuildFactor(const Player& player, const ThingTemplate& type)
{
	return costFactor(collectDiscounts(player, [&](const CostModifierUpgradeModuleData& data)
	{
		return !data.m_retailSlaughter && !data.m_retailUpgradeDiscount && data.m_retailFilter.matchesTemplate(type);
	}));
}

Real CostModifierUpgrade::retailUpgradeFactor(const Player& player, const UpgradeTemplate& upgrade)
{
	return costFactor(collectDiscounts(player, [&](const CostModifierUpgradeModuleData& data)
	{
		return !data.m_retailSlaughter && data.m_retailUpgradeDiscount && (data.m_retailUpgrades.empty() ||
			std::any_of(data.m_retailUpgrades.begin(), data.m_retailUpgrades.end(), [&](const AsciiString& name)
			{
				return name.compareNoCase(upgrade.getUpgradeName()) == 0;
			}));
	}));
}

Real CostModifierUpgrade::retailSlaughterFactor(const Player& player)
{
	std::size_t index = 0;
	Real change = 0.0f;
	visitActiveRetailModifiers(player, [&](const CostModifierUpgradeModuleData& data)
	{
		if (!data.m_retailSlaughter)
			return;
		if (index < data.m_retailPercentages.size())
			change = data.m_retailPercentages[index];
		++index;
	});
	return std::max(0.0f, 1.0f + change);
}

Bool CostModifierUpgrade::retailLabel(const Object& object, AsciiString& label, Real& discount)
{
	const Player* player = object.getControllingPlayer();
	if (!player)
		return FALSE;
	for (BehaviorModule** module = object.getBehaviorModules(); *module; ++module)
	{
		const auto* data = activeRetailModifier(*module);
		if (!data || data->m_retailSlaughter || data->m_retailLabel.isEmpty() || data->m_retailLabel.compareNoCase("GUI:Blank") == 0)
			continue;
		const auto discounts = collectDiscounts(*player, [data](const CostModifierUpgradeModuleData& other)
		{
			return &other == data;
		});
		if (discounts.empty())
			continue;
		label = data->m_retailLabel;
		discount = -discounts.front().change();
		return TRUE;
	}
	return FALSE;
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

const RetailRegistryDump::Registration kDumpPercentage(parserAddress(CostModifierUpgradeModuleData::parsePercentage), "percent",
	[](const unsigned char*, const void*, const unsigned char* object) { return DecodedField{ RetailRegistryDump::formatReal(reinterpret_cast<const CostModifierUpgradeModuleData*>(object)->m_percentage) }; });
}
