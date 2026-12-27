#include "PreRTS.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/RetailProbeWorldFormat.h"
#include "GameLogic/RetailTestCommands.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

namespace
{
struct EveryWatch
{
	unsigned int from = 0;
	unsigned int to = 0;
	unsigned int step = 1;
	std::string path;
	FILE* file = nullptr;
};

struct WatchRegistry
{
	std::vector<EveryWatch> items;

	~WatchRegistry() { clear(); }

	void clear()
	{
		for (EveryWatch& watch : items)
		{
			if (watch.file)
			{
				std::fclose(watch.file);
				watch.file = nullptr;
			}
		}
		items.clear();
	}
};

WatchRegistry s_watches;

bool matches(std::string_view filter, const char* value)
{
	return filter.empty() || filter == "*" || stricmp(std::string(filter).c_str(), value) == 0;
}

bool parseUnsigned(std::string_view text, unsigned int& out)
{
	if (text.empty())
		return false;
	std::string copy(text);
	char* end = nullptr;
	unsigned long val = std::strtoul(copy.c_str(), &end, 10);
	if (!end || *end != '\0')
		return false;
	out = static_cast<unsigned int>(val);
	return true;
}

const char* hordeAttackStateName(const Object* anchor)
{
	const auto* hordeAI = anchor ? dynamic_cast<const HordeAIUpdate*>(anchor->getAI()) : nullptr;
	if (!hordeAI)
		return "-";
	if (hordeAI->isEngaging())
		return "engaged";
	if (hordeAI->isCharging())
		return "charge";
	if (hordeAI->isApproachingAttackTarget())
		return "approach";
	return "none";
}

const char* attackStepName(StateID step)
{
	switch (step)
	{
		case AttackStateMachine::CHASE_TARGET: return "chase";
		case AttackStateMachine::APPROACH_TARGET: return "approach";
		case AttackStateMachine::AIM_AT_TARGET: return "aim";
		case AttackStateMachine::FIRE_WEAPON: return "fire";
		default: return nullptr;
	}
}

RetailProbeWorld::ObjectRow buildRow(Object* obj, UnsignedInt frame, const char* prefix)
{
	RetailProbeWorld::ObjectRow row;
	const Player* owner = obj->getControllingPlayer();
	const Coord3D* pos = obj->getPosition();
	const BodyModuleInterface* body = obj->getBodyModule();
	AIUpdateInterface* ai = obj->getAI();
	const PhysicsBehavior* physics = obj->getPhysics();

	row.prefix = prefix;
	row.frame = frame;
	row.id = static_cast<unsigned int>(obj->getID());
	row.templateName = obj->getTemplate()->getName().str();
	row.owner = owner ? owner->getPlayerIndex() : -1;
	row.posX = pos->x;
	row.posY = pos->y;
	row.posZ = pos->z;
	row.heading = obj->getOrientation();
	row.health = body ? body->getHealth() : 0.0f;
	row.maxHealth = body ? body->getMaxHealth() : 0.0f;
	row.aiState = ai ? static_cast<int>(ai->getAIStateType()) : -1;

	if (ai)
	{
		const Object* goalObj = ai->getGoalObject();
		row.goalObj = goalObj ? static_cast<unsigned int>(goalObj->getID()) : 0u;
		const Coord3D* goal = ai->getGoalPosition();
		row.hasGoal = true;
		row.goalX = goal->x;
		row.goalY = goal->y;
		row.goalZ = goal->z;
		const Coord3D* requested = ai->friend_getRequestedDestination();
		row.hasRequestedDestination = true;
		row.requestedDestinationX = requested->x;
		row.requestedDestinationY = requested->y;
		row.requestedDestinationZ = requested->z;
		row.attackStep = attackStepName(ai->getAttackStep());
		row.orderFrame = ai->getTracedOrderFrame();
		row.hasLocType = true;
		row.locType = static_cast<int>(ai->getLocomotorGoalTypeInt());
		if (ai->hasLocomotorGoalPosition())
		{
			const Coord3D& locGoal = ai->getLocomotorGoalData();
			row.hasLocGoal = true;
			row.locGoalX = locGoal.x;
			row.locGoalY = locGoal.y;
			row.locGoalZ = locGoal.z;
		}
	}

	if (physics)
	{
		row.hasMoveSpeed = true;
		row.moveSpeed = physics->getVelocityMagnitude();
	}

	WeaponSlotType weaponSlot = PRIMARY_WEAPON;
	const Weapon* weapon = obj->getCurrentWeapon(&weaponSlot);
	if (weapon && weapon->getTemplate())
	{
		row.hasWeapon = true;
		row.weaponSlot = static_cast<int>(weaponSlot);
		row.weaponName = weapon->getTemplate()->getName().str();
		row.windUpFrame = weapon->getTracedWindUpFrame();
	}

	const Object* container = obj->getContainedBy();
	if (container)
	{
		row.hasContainedBy = true;
		row.containedBy = static_cast<unsigned int>(container->getID());
	}

	if (HordeContain::isHordeMember(obj))
	{
		const Object* anchor = HordeContain::getAnchor(obj);
		if (anchor)
		{
			row.hasHorde = true;
			row.horde = static_cast<unsigned int>(anchor->getID());
		}
		row.hasMemberState = true;
		row.memberAiState = row.aiState;
		row.memberSubState = hordeAttackStateName(anchor);
	}
	else if (HordeContain::get(obj) != nullptr)
	{
		row.hasMemberState = true;
		row.memberAiState = row.aiState;
		row.memberSubState = hordeAttackStateName(obj);
	}

	const Bool stealthed = obj->testStatus(OBJECT_STATUS_STEALTHED);
	const Bool detected = obj->testStatus(OBJECT_STATUS_DETECTED);
	const Bool canStealth = obj->testStatus(OBJECT_STATUS_CAN_STEALTH);
	const Bool camouflaged = obj->getLogicModelConditions().test(MODELCONDITION_INVISIBLE_CAMOUFLAGE);
	if (stealthed || detected || canStealth || camouflaged || obj->getStealth())
	{
		row.hasStealth = true;
		row.stealthed = stealthed != FALSE;
		row.detected = detected != FALSE;
		row.canStealth = canStealth != FALSE;
		row.camouflaged = camouflaged != FALSE;
	}

	if (const AttributeModifierHelper* modifiers = obj->getAttributeModifierHelper())
	{
		for (const AttributeModifierRules::Active& active : modifiers->getStack().active())
			if (const ModifierListTemplate* list = TheAttributeModifierStore->get(active.list))
				row.attributeModifiers.push_back(list->m_name.str());
	}

	return row;
}

void writeWorldObjects(FILE* out, const char* prefix, UnsignedInt frame, std::string_view playerFilter, std::string_view targetFilter)
{
	if (ThePlayerList && matches(targetFilter, "global"))
	{
		for (Int index = 0; index < ThePlayerList->getPlayerCount(); ++index)
		{
			const Player* player = ThePlayerList->getNthPlayer(index);
			if (!player)
				continue;
			const char* ownerName = TheNameKeyGenerator->keyToName(player->getPlayerNameKey()).str();
			if (!matches(playerFilter, ownerName))
				continue;
			const Money* money = player->getMoney();
			const std::string line = RetailProbeWorld::formatGlobalResourcesRow(
				prefix, frame, player->getPlayerIndex(), money ? money->countMoney() : 0u);
			std::fwrite(line.data(), 1, line.size(), out);
		}
	}
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Player* owner = obj->getControllingPlayer();
		const char* templateName = obj->getTemplate()->getName().str();
		if (!matches(targetFilter, templateName))
			continue;
		const char* ownerName = owner ? TheNameKeyGenerator->keyToName(owner->getPlayerNameKey()).str() : "";
		if (!matches(playerFilter, ownerName))
			continue;
		const std::string line = RetailProbeWorld::formatObjectRow(buildRow(obj, frame, prefix));
		std::fwrite(line.data(), 1, line.size(), out);
	}
}

void dumpWorld(const RetailTestCommands::Context& ctx)
{
	const char* path = ctx.argument && *ctx.argument ? ctx.argument : nullptr;
	FILE* out = path ? std::fopen(path, "a") : stderr;
	if (!out)
		return;
	if (path)
		std::fseek(out, 0, SEEK_END);
	if (path && std::ftell(out) == 0)
		std::fprintf(out, "#\tfps=%d\n", LOGICFRAMES_PER_SECOND);
	writeWorldObjects(out, path ? "" : "PROBE\t", ctx.frame, ctx.playerName, ctx.targetName);
	if (path)
		std::fclose(out);
}

void scheduleDumpWorldEvery(const RetailTestCommands::Context& ctx)
{
	unsigned int from = 0;
	unsigned int to = 0;
	if (!parseUnsigned(ctx.playerName, from))
		return;
	if (!parseUnsigned(ctx.targetName ? ctx.targetName : "", to))
		return;
	if (to < from)
		return;
	const unsigned int step = ctx.ordinal > 0 ? static_cast<unsigned int>(ctx.ordinal) : 1u;
	const char* path = ctx.argument && *ctx.argument ? ctx.argument : nullptr;
	if (!path)
		return;
	FILE* file = std::fopen(path, "w");
	if (!file)
		return;
	std::fprintf(file, "#\tfps=%d\n", LOGICFRAMES_PER_SECOND);
	EveryWatch watch;
	watch.from = from;
	watch.to = to;
	watch.step = step;
	watch.path = path;
	watch.file = file;
	s_watches.items.push_back(std::move(watch));
}

void resetProbeWorldWatch()
{
	s_watches.clear();
}
}

namespace RetailTestCommands
{
void runProbeWorldWatch(unsigned int frame)
{
	for (auto it = s_watches.items.begin(); it != s_watches.items.end();)
	{
		if (frame >= it->from && frame <= it->to && ((frame - it->from) % it->step) == 0)
		{
			writeWorldObjects(it->file, "", frame, "*", "*");
		}
		if (frame >= it->to)
		{
			if (it->file)
			{
				std::fclose(it->file);
				it->file = nullptr;
			}
			it = s_watches.items.erase(it);
		}
		else
		{
			++it;
		}
	}
}

void registerRetailProbeWorldTestCommands()
{
	registerAction("probe-world", dumpWorld);
	registerAction("probe-world-every", scheduleDumpWorldEvery);
	registerSceneReset(resetProbeWorldWatch);
}
}
