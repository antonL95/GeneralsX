#include "PreRTS.h"
#include "GameLogic/RetailFeatureTestCommands.h"

#include "Common/MessageStream.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/CommandButtonRules.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/Armor.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/FeatureFence.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iterator>
#include <map>
#include <optional>
#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace
{
struct FeatureCase
{
	Int playerIndex;
	Coord3D position;
	Real radius;
	std::string action;
	std::string unit;
	std::optional<UnsignedInt> cost;
	bool reported = false;

	bool inRange(const Object& object) const
	{
		const Coord3D* location = object.getPosition();
		const Real dx = location->x - position.x;
		const Real dy = location->y - position.y;
		return dx * dx + dy * dy <= radius * radius;
	}

	bool contains(const Object& object) const
	{
		const Player* player = object.getControllingPlayer();
		return player && player->getPlayerIndex() == playerIndex && inRange(object);
	}
};

std::map<std::string, FeatureCase> cases;

struct Rows
{
	FILE* out;
	const char* id;

	void name(const char* kind, const char* key, const char* field, const char* value) const
	{
		std::fprintf(out, "%s\t%s\t%s\t%s\t%s\n", id, kind, key, field, value);
	}

	void number(const char* kind, const char* key, const char* field, double value) const
	{
		std::fprintf(out, "%s\t%s\t%s\t%s\t%.10g\n", id, kind, key, field, value);
	}
};

void writeArmorSet(const Rows& rows, const Object& object, const ThingTemplate& type)
{
	ArmorSetFlags flags;
	for (Int i = 0; i < ARMORSET_COUNT; ++i)
		flags.set(i, object.testArmorSetFlag(static_cast<ArmorSetType>(i)));
	const ArmorTemplateSet* current = type.findArmorTemplateSet(flags);
	if (!current || !current->getArmorTemplate() || !TheArmorStore)
		return;

	const auto& sets = type.getArmorTemplateSets();
	const auto index = current - sets.data();
	for (const auto& entry : TheArmorStore->getArmorTemplates())
	{
		if (&entry.second != current->getArmorTemplate())
			continue;
		const std::string field = "set" + std::to_string(index);
		rows.name("armorset", type.getName().str(), field.c_str(), TheNameKeyGenerator->keyToName(entry.first).str());
		return;
	}
}

void writeWeaponSet(const Rows& rows, const Object& object, const ThingTemplate& type)
{
	const WeaponTemplateSet* current = type.findWeaponTemplateSet(object.getWeaponSetFlags());
	if (!current)
		return;

	const auto index = current - type.getWeaponTemplateSets().data();
	const std::string set = "set" + std::to_string(index) + ".slot";
	for (Int i = PRIMARY_WEAPON; i <= TERTIARY_WEAPON; ++i)
	{
		const Weapon* weapon = object.getWeaponInWeaponSlot(static_cast<WeaponSlotType>(i));
		if (weapon)
			rows.name("weaponset", type.getName().str(), (set + std::to_string(i)).c_str(), weapon->getName().str());
	}
}

void writeLocomotorSet(const Rows& rows, const Object& object, const char* name)
{
	const AIUpdateInterface* ai = object.getAI();
	const Locomotor* locomotor = ai ? ai->getCurLocomotor() : nullptr;
	if (!locomotor)
		return;

	constexpr Int surveySetIndices[] = {0, 1, 2, 3, 4, 5, 6, -1, 7, 8, 16, 11, 10, 9};
	const Int activeSet = ai->getCurLocomotorSetType();
	if (activeSet < 0 || activeSet >= static_cast<Int>(std::size(surveySetIndices)) || surveySetIndices[activeSet] < 0)
		return;

	const std::string prefix = "set" + std::to_string(surveySetIndices[activeSet]);
	const LocomotorTemplate* type = locomotor->getTemplate();
	const LocomotorTemplate* base = type->getRotwkVariantBase();
	rows.name("locoset", name, (prefix + ".locomotor").c_str(), (base ? base : type)->getName().str());
	rows.number("locoset", name, (prefix + ".speed").c_str(), type->getMaxSpeed() * static_cast<Real>(LOGICFRAMES_PER_SECOND));
}

std::string describeModifiers(const Object& owner, const char* prefix)
{
	std::vector<std::string> entries;
	const AttributeModifierHelper* helper = owner.getAttributeModifierHelper();
	if (helper && TheAttributeModifierStore)
	{
		for (const AttributeModifierRules::Active& active : helper->getStack().active())
		{
			const ModifierListTemplate* list = TheAttributeModifierStore->get(active.list);
			if (list)
				entries.push_back(std::string(prefix) + list->m_name.str() + ":" + AttributeModifierRules::categoryNames()[list->m_def.category]);
		}
	}
	std::sort(entries.begin(), entries.end());
	std::string joined;
	for (const std::string& entry : entries)
		joined += (joined.empty() ? "" : ",") + entry;
	return joined;
}

void writeModifiers(const Rows& rows, const Object& object, const char* name)
{
	std::string own = describeModifiers(object, "");
	const Object* container = object.getContainedBy();
	if (container && HordeContain::get(container))
	{
		const std::string inherited = describeModifiers(*container, "container.");
		if (!inherited.empty())
			own += (own.empty() ? "" : ",") + inherited;
	}
	rows.name("object", name, "modifiers", own.empty() ? "-" : own.c_str());
}

void writeObject(const Rows& rows, const Object& object)
{
	const ThingTemplate& type = *object.getTemplate();
	const char* name = type.getName().str();
	rows.number("object", name, "build_time", type.friend_getBuildTime());
	if (const BodyModuleInterface* body = object.getBodyModule())
		rows.number("object", name, "max_health", body->getMaxHealth());
	rows.number("object", name, "vision", object.getBaseVisionRange());
	rows.number("object", name, "vision_effective", object.getVisionRange());
	if (const ExperienceTracker* experience = object.getExperienceTracker())
		rows.number("object", name, "level", experience->getRank());
	writeModifiers(rows, object, name);
	rows.number("object", name, "shroud", type.friend_calcShroudClearingRange());
	rows.number("object", name, "command_points", type.getRotWKObjectData().commandPoints);
	rows.number("object", name, "bounty", type.getRotWKObjectData().bountyValue);
	rows.number("object", name, "buildable", static_cast<Int>(type.getBuildable()));
	rows.name("object", name, "command_set", type.friend_getCommandSetString().str());
	rows.name("object", name, "live_command_set", object.getCommandSetString().str());
	writeArmorSet(rows, object, type);
	writeWeaponSet(rows, object, type);
	writeLocomotorSet(rows, object, name);
}

void writeHordeMembers(const Rows& rows, const Object& object, std::set<std::string>& reported)
{
	const HordeContain* horde = HordeContain::get(&object);
	if (!horde)
		return;

	for (const Object* member : *horde->getContainedItemsList())
	{
		const char* name = member->getTemplate()->getName().str();
		if (!member->isEffectivelyDead() && reported.insert(name).second)
			writeObject(rows, *member);
	}
}

void neutral(const RetailTestCommands::Context& ctx)
{
	Player* first = ctx.player;
	Player* second = ctx.findPlayer(ctx.targetName);
	if (!first || !second || first == second)
	{
		std::fprintf(stderr, "TEST frame %u: feature-neutral requires two different players\n", ctx.frame);
		return;
	}
	first->setPlayerRelationship(second, NEUTRAL);
	second->setPlayerRelationship(first, NEUTRAL);
}

void queueButton(const RetailTestCommands::Context& ctx)
{
	Object* producer = ctx.requireObject(true);
	if (!producer || !ctx.player || producer->getControllingPlayer() != ctx.player)
		return;

	ProductionUpdateInterface* production = producer->getProductionUpdateInterface();
	const CommandSet* set = TheRetailCommandCatalog
		? TheRetailCommandCatalog->findCommandSet(producer->getCommandSetString()) : nullptr;
	for (Int slot = 0; production && set && slot < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++slot)
	{
		const CommandButton* button = set->getCommandButton(slot);
		if (!button || button->getCommandType() != GUI_COMMAND_UNIT_BUILD || !button->getThingTemplate() ||
			button->getName().compareNoCase(ctx.argument) != 0)
			continue;

		const PlayerIndex player = ctx.player->getPlayerIndex();
		GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
		select->friend_setPlayerIndex(player);
		select->appendBooleanArgument(TRUE);
		select->appendObjectIDArgument(producer->getID());
		GameMessage* queue = TheMessageStream->appendMessage(GameMessage::MSG_QUEUE_UNIT_CREATE);
		queue->friend_setPlayerIndex(player);
		queue->appendIntegerArgument(button->getThingTemplate()->getTemplateID());
		queue->appendIntegerArgument(production->requestUniqueUnitID());
		std::fprintf(stderr, "TEST frame %u: feature-queuebutton %s on object %u player=%d\n",
			ctx.frame, ctx.argument, static_cast<unsigned>(producer->getID()), player);
		return;
	}
	std::fprintf(stderr, "TEST frame %u: feature-queuebutton cannot resolve %s on object %u\n",
		ctx.frame, ctx.argument, static_cast<unsigned>(producer->getID()));
}

void registerCase(const RetailTestCommands::Context& ctx)
{
	if (!RetailTestCommands::sceneRowsPath())
		return;
	if (!ctx.player || !*ctx.argument || !ctx.hasPosition || !std::isfinite(ctx.position.x) ||
		!std::isfinite(ctx.position.y) || !std::isfinite(ctx.angle) || ctx.angle <= 0.0f)
	{
		std::fprintf(stderr, "TEST frame %u: invalid feature-case %s\n", ctx.frame, ctx.argument);
		return;
	}

	const std::string id(ctx.argument);
	std::string action;
	std::string unit;
	const auto firstDot = id.find('.');
	const auto secondDot = firstDot == std::string::npos ? std::string::npos : id.find('.', firstDot + 1);
	if (secondDot != std::string::npos)
	{
		action = id.substr(firstDot + 1, secondDot - firstDot - 1);
		unit = id.substr(secondDot + 1);
	}
	cases.insert_or_assign(id, FeatureCase{
		ctx.player->getPlayerIndex(), ctx.position, ctx.angle, std::move(action), std::move(unit), std::nullopt});
	FeatureFence::registerCase(id, ctx.player->getPlayerIndex(), ctx.position, ctx.angle);
}

void reportCase(const RetailTestCommands::Context& ctx)
{
	const auto found = cases.find(ctx.argument);
	if (!ctx.player || found == cases.end() || found->second.playerIndex != ctx.player->getPlayerIndex())
	{
		std::fprintf(stderr, "TEST frame %u: unknown feature-case %s\n", ctx.frame, ctx.argument);
		return;
	}

	FILE* out = std::fopen(RetailTestCommands::sceneRowsPath(), "a");
	if (!out)
	{
		std::fprintf(stderr, "TEST frame %u: feature-row cannot open %s\n", ctx.frame, RetailTestCommands::sceneRowsPath());
		return;
	}

	FeatureCase& feature = found->second;
	const Rows rows{out, ctx.argument};
	if (feature.action == "train")
	{
		if (feature.cost)
			rows.number("object", feature.unit.c_str(), "cost", *feature.cost);
		else
			rows.name("object", feature.unit.c_str(), "cost", "missing");
	}

	std::set<std::string> reported;
	for (const Object* object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		const char* name = object->getTemplate()->getName().str();
		if (object->isEffectivelyDead() || (!feature.unit.empty() && feature.unit != name) ||
			!(feature.action == "spawn" ? feature.inRange(*object) : feature.contains(*object)) ||
			!reported.insert(name).second)
			continue;

		writeObject(rows, *object);
		writeHordeMembers(rows, *object, reported);
	}
	if (reported.empty() && !feature.unit.empty())
		rows.name("object", feature.unit.c_str(), "max_health", "missing");

	if (std::fclose(out) != 0)
		std::fprintf(stderr, "TEST frame %u: feature-row cannot write %s\n", ctx.frame, RetailTestCommands::sceneRowsPath());
	else
		FeatureFence::finishCase(ctx.argument);
	feature.reported = true;
}

void reportUpgrade(const RetailTestCommands::Context& ctx)
{
	if (!RetailTestCommands::sceneRowsPath() || !*ctx.targetName || !*ctx.argument || !TheUpgradeCenter)
		return;

	FILE* out = std::fopen(RetailTestCommands::sceneRowsPath(), "a");
	if (!out)
	{
		std::fprintf(stderr, "TEST frame %u: feature-upgrade cannot open %s\n", ctx.frame, RetailTestCommands::sceneRowsPath());
		return;
	}

	const Rows rows{out, ctx.argument};
	if (const UpgradeTemplate* tmpl = TheUpgradeCenter->findUpgrade(ctx.targetName))
	{
		rows.number("upgrade", tmpl->getUpgradeName().str(), "cost", tmpl->getCost());
		rows.number("upgrade", tmpl->getUpgradeName().str(), "build_time", tmpl->getBuildTime());
	}
	else
	{
		rows.name("upgrade", ctx.targetName, "cost", "missing");
		rows.name("upgrade", ctx.targetName, "build_time", "missing");
	}
	if (std::fclose(out) != 0)
		std::fprintf(stderr, "TEST frame %u: feature-upgrade cannot write %s\n", ctx.frame, RetailTestCommands::sceneRowsPath());
}
}

void RetailFeatureTestCommands::recordUnitPurchase(const Object& producer, const ThingTemplate& unit, UnsignedInt withdrawn)
{
	if (!RetailTestCommands::sceneRowsPath())
		return;

	for (auto& entry : cases)
	{
		FeatureCase& feature = entry.second;
		if (!feature.reported && feature.action == "train" && feature.unit == unit.getName().str() &&
			feature.contains(producer))
			feature.cost = withdrawn;
	}
}

namespace RetailTestCommands
{
void resetFeatureCases()
{
	cases.clear();
}

void registerRetailFeatureTestCommands()
{
	registerAction("feature-neutral", neutral);
	registerAction("feature-queuebutton", queueButton);
	registerAction("feature-case", registerCase);
	registerAction("feature-row", reportCase);
	registerAction("feature-upgrade", reportUpgrade);
}
}
