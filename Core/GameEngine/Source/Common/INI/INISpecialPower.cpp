/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: INISpecialPower.cpp //////////////////////////////////////////////////////////////////////
// Author: Colin Day, April 2002
// Desc:   Special Power INI database
///////////////////////////////////////////////////////////////////////////////////////////////////

// USER INCLUDES //////////////////////////////////////////////////////////////////////////////////
#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/INI.h"
#include "Common/ModelState.h"
#include "Common/Player.h"
#include "Common/SpecialPower.h"
#include "Common/SpecialPowerINI.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/Object.h"
#include "GameLogic/WeaponNuggetRules.h"

#include <algorithm>
#include <string_view>

namespace
{
constexpr UnsignedInt FILTER_SELF = 1u << 0;
constexpr UnsignedInt FILTER_ALLIES = 1u << 1;
constexpr UnsignedInt FILTER_ENEMIES = 1u << 2;
constexpr UnsignedInt FILTER_NEUTRALS = 1u << 3;
constexpr UnsignedInt FILTER_SAME_PLAYER = 1u << 13;

Bool matchesObjectWithKindPolicy(const SpecialPowerObjectFilter& filter, const Object* source, const Object* target,
	const Player* sourcePlayer, bool* damageNameMatch)
{
	constexpr UnsignedInt relationshipRules = FILTER_SELF | FILTER_ALLIES | FILTER_ENEMIES | FILTER_NEUTRALS | FILTER_SAME_PLAYER;
	const WeaponNuggetRules::FilterRules rules{ (filter.m_rules & relationshipRules) != 0,
		(filter.m_rules & SpecialPowerObjectFilter::RULE_ALL) != 0,
		(filter.m_rules & SpecialPowerObjectFilter::RULE_NONE) != 0,
		filter.m_includeKinds.any(), !filter.m_includeObjects.empty() };
	const auto relationship = [&]()
	{
		const Relationship relation = sourcePlayer ? sourcePlayer->getRelationship(target->getTeam())
			: source ? source->getRelationship(target) : NEUTRAL;
		const Player* player = sourcePlayer || !source ? sourcePlayer : source->getControllingPlayer();
		WeaponNuggetRules::FilterFacts facts{};
		facts.wantsSelf = (filter.m_rules & FILTER_SELF) != 0;
		facts.wantsAllies = (filter.m_rules & FILTER_ALLIES) != 0;
		facts.wantsEnemies = (filter.m_rules & FILTER_ENEMIES) != 0;
		facts.wantsNeutrals = (filter.m_rules & FILTER_NEUTRALS) != 0;
		facts.wantsSamePlayer = (filter.m_rules & FILTER_SAME_PLAYER) != 0;
		facts.isSelf = source == target;
		facts.isAlly = relation == ALLIES;
		facts.isEnemy = relation == ENEMIES;
		facts.isNeutral = relation == NEUTRAL;
		facts.isSamePlayer = player && player == target->getControllingPlayer();
		return WeaponNuggetRules::relationshipMatches(facts);
	};
	const AsciiString& name = target->getTemplate()->getName();
	const auto named = [&name](const AsciiString& other)
	{
		return stricmp(name.str(), other.str()) == 0;
	};
	const auto includedByName = [&]() {
		if (!damageNameMatch)
			return std::any_of(filter.m_includeObjects.begin(), filter.m_includeObjects.end(), named);
		const auto& equivalents = target->getTemplate()->getRotWKObjectData().equivalentTo;
		const bool none = (filter.m_rules & SpecialPowerObjectFilter::RULE_NONE) != 0;
		const auto equal = [](const AsciiString& a, const AsciiString& b) { return stricmp(a.str(), b.str()) == 0; };
		for (const auto& token : filter.m_includeObjects)
		{
			if (WeaponNuggetRules::includesDamageName(name, equivalents, token, none, equal))
			{
				*damageNameMatch = true;
				return true;
			}
		}
		return false;
	};
	const Bool requireAllKinds = damageNameMatch && WeaponNuggetRules::damageScalarRequiresAllIncludedKinds(
		(filter.m_rules & SpecialPowerObjectFilter::RULE_NONE) != 0,
		(filter.m_rules & SpecialPowerObjectFilter::RULE_ANY) != 0);
	const auto includedByKind = [&]() -> Bool
	{
		if (!filter.m_includeKinds.any())
			return FALSE;
		return requireAllKinds ? target->isKindOfMulti(filter.m_includeKinds, KindOfMaskType())
			: target->isAnyKindOf(filter.m_includeKinds);
	};
	const auto excluded = [&]()
	{
		return target->isAnyKindOf(filter.m_excludeKinds) ||
			std::any_of(filter.m_excludeObjects.begin(), filter.m_excludeObjects.end(), named);
	};
	return WeaponNuggetRules::filterMatchesLazily(rules, relationship, includedByName, includedByKind, excluded);
}
}

Bool SpecialPowerObjectFilter::isActive() const
{
	return (m_rules & (RULE_ALL | RULE_ANY)) != 0 || m_includeKinds.any() || !m_includeObjects.empty();
}

Bool SpecialPowerObjectFilter::matchesObject(const Object* source, const Object* target, const Player* sourcePlayer) const
{
	return matchesObjectWithKindPolicy(*this, source, target, sourcePlayer, nullptr);
}

Bool SpecialPowerObjectFilter::matchesDamageScalarObject(const Object* source, const Object* target, bool& byName) const
{
	byName = false;
	return matchesObjectWithKindPolicy(*this, source, target, nullptr, &byName);
}

Bool SpecialPowerObjectFilter::sharesResultsWith(const SpecialPowerObjectFilter& other) const
{
	return (m_rules & FILTER_SELF) == 0 && m_rules == other.m_rules && m_includeKinds == other.m_includeKinds &&
		m_excludeKinds == other.m_excludeKinds && m_includeObjects == other.m_includeObjects &&
		m_excludeObjects == other.m_excludeObjects;
}

Bool SpecialPowerRequirementsMemo::playerHasAnyBuildings(const SpecialPowerObjectFilter& filter, const Player& player, const Object* source)
{
	for (const Entry& entry : m_entries)
	{
		if (filter.sharesResultsWith(*entry.filter))
			return entry.met;
	}
	const Bool met = player.hasAnyBuildings(filter, source, TRUE);
	if ((filter.m_rules & FILTER_SELF) == 0)
		m_entries.push_back({ &filter, met });
	return met;
}

Bool SpecialPowerObjectFilter::matchesTemplate(const ThingTemplate& thing) const
{
	const auto matchesName = [&thing](const AsciiString& name)
	{
		return stricmp(name.str(), thing.getName().str()) == 0;
	};
	if (thing.isAnyKindOf(m_excludeKinds) ||
		std::any_of(m_excludeObjects.begin(), m_excludeObjects.end(), matchesName))
		return FALSE;

	if (m_includeKinds.any() || !m_includeObjects.empty())
		return thing.isAnyKindOf(m_includeKinds) ||
			std::any_of(m_includeObjects.begin(), m_includeObjects.end(), matchesName);

	return (m_rules & RULE_NONE) == 0;
}

void SpecialPowerObjectFilter::parse(INI* ini, void*, void* store, const void*)
{
	SpecialPowerObjectFilter filter;
	filter.addTokens(ini, ini->getNextToken());
	*static_cast<SpecialPowerObjectFilter*>(store) = std::move(filter);
}

void SpecialPowerObjectFilter::addTokens(INI* ini, const char* token)
{
	static constexpr const char* rules[] =
	{
		"SELF", "ALLIES", "ENEMIES", "NEUTRALS", "SUICIDE", "NOT_SIMILAR", "NOT_AIRBORNE",
		"PROJECTILES", "SAME_HEIGHT_ONLY", "MINES", "ALL", "ANY", "NONE", "SAME_PLAYER", nullptr
	};
	static_assert(std::string_view(rules[10]) == "ALL");
	static_assert(std::string_view(rules[11]) == "ANY");
	static_assert(std::string_view(rules[12]) == "NONE");
	for (; token; token = ini->getNextTokenOrNull())
	{
		if (token[0] == '+' || token[0] == '-')
		{
			if (!token[1])
				throw INI_INVALID_DATA;
			const Bool include = token[0] == '+';
			const char* name = token + 1;
			const char* const* kinds = KindOfMaskType::getBitNames();
			Int index = 0;
			while (kinds[index] && stricmp(name, kinds[index]) != 0)
				++index;
			if (kinds[index])
				(include ? m_includeKinds : m_excludeKinds).set(index);
			else
				(include ? m_includeObjects : m_excludeObjects).emplace_back(name);
		}
		else
		{
			const char* rule = stricmp(token, "NEUTRAL") == 0 ? "NEUTRALS" : token;
			m_rules |= 1u << INI::scanIndexList(rule, rules);
		}
	}
}

void SpecialPowerAnimation::parse(INI* ini, void*, void* store, const void*)
{
	SpecialPowerAnimation anim;
	anim.m_condition = INI::scanIndexList(ini->getNextSubToken("AnimState"), ModelConditionFlags::getBitNames());
	anim.m_duration = INI::scanUnsignedInt(ini->getNextSubToken("AnimTime"));
	if (const char* token = ini->getNextTokenOrNull(ini->getSepsColon()))
	{
		if (stricmp(token, "TriggerTime") != 0)
			throw INI_INVALID_DATA;
		anim.m_triggerTime = INI::scanUnsignedInt(ini->getNextToken(ini->getSepsColon()));
	}
	*static_cast<SpecialPowerAnimation*>(store) = anim;
}

void parseSpecialPowerModelCondition(INI* ini, void*, void* store, const void*)
{
	*static_cast<Int*>(store) =
		INI::scanIndexList(ini->getNextSubToken("ModelConditionState"), ModelConditionFlags::getBitNames());
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void INI::parseSpecialPowerDefinition( INI *ini )
{
	SpecialPowerStore::parseSpecialPowerDefinition(ini);
}



