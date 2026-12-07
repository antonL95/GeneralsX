#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

#if !RTS_GENERALS
namespace
{
struct DamageSlot
{
	std::string targetTemplate;
	std::string attackerTemplate;
	ObjectID targetId = INVALID_ID;
	std::vector<ObjectID> attackerIds;
	Coord3D targetPos = {0.0f, 0.0f, 0.0f};
	Real prevHealth = 0.0f;
	Real totalDamage = 0.0f;
	UnsignedInt hitCount = 0;
	UnsignedInt firstHitFrame = 0;
	Real distanceAtFirstHit = 0.0f;
	Real hit1After = 0.0f;
};

bool s_watching = false;
std::string s_sceneId;
Int s_playerIndex = -1;
std::vector<DamageSlot> s_slots;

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
	s_slots.clear();
}

Real dist2D(const Coord3D& a, const Coord3D& b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return std::sqrt(dx * dx + dy * dy);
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

void registerSlot(const RetailTestCommands::Context& ctx, bool issueAttackOrder)
{
	if (!s_watching || !TheGameLogic || !ctx.player || !ctx.targetName || !*ctx.targetName || !ctx.argument || !*ctx.argument)
		return;

	const Real radius = ctx.angle > 0.0f ? ctx.angle : 250.0f;
	const Real attackerRadius = radius + 150.0f;
	Object* bestTarget = nullptr;
	Real bestTargetDist = radius + 1.0f;
	Object* bestAttacker = nullptr;
	Real bestAttackerDist = attackerRadius + 1.0f;

	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || !obj->getTemplate() || !obj->getPosition())
			continue;
		const Real d = dist2D(*obj->getPosition(), ctx.position);
		if (obj->getControllingPlayer() == ctx.player)
		{
			if (d <= attackerRadius && d < bestAttackerDist && obj->getTemplate()->getName().compareNoCase(ctx.targetName) == 0)
			{
				bestAttacker = obj;
				bestAttackerDist = d;
			}
		}
		else
		{
			if (d <= radius && d < bestTargetDist && obj->getTemplate()->getName().compareNoCase(ctx.argument) == 0)
			{
				bestTarget = obj;
				bestTargetDist = d;
			}
		}
	}

	DamageSlot slot;
	slot.targetTemplate = ctx.argument;
	slot.attackerTemplate = ctx.targetName;
	slot.targetPos = ctx.position;
	if (bestTarget && bestTarget->getBodyModule())
	{
		slot.targetId = bestTarget->getID();
		slot.targetPos = *bestTarget->getPosition();
		slot.prevHealth = bestTarget->getBodyModule()->getHealth();
	}
	if (bestAttacker && bestAttacker->getPosition())
	{
		const Coord3D anchor = *bestAttacker->getPosition();
		for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player || !obj->getPosition())
				continue;
			const Coord3D* p = obj->getPosition();
			if (std::fabs(p->x - anchor.x) < 250.0f && std::fabs(p->y - anchor.y) < 250.0f)
				slot.attackerIds.push_back(obj->getID());
		}
		if (issueAttackOrder && bestTarget && TheMessageStream)
		{
			const PlayerIndex playerIndex = ctx.player->getPlayerIndex();
			GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			select->friend_setPlayerIndex(playerIndex);
			select->appendBooleanArgument(TRUE);
			select->appendObjectIDArgument(bestAttacker->getID());
			GameMessage* attack = TheMessageStream->appendMessage(GameMessage::MSG_DO_ATTACK_OBJECT);
			attack->friend_setPlayerIndex(playerIndex);
			attack->appendObjectIDArgument(bestTarget->getID());
		}
	}
	s_slots.push_back(std::move(slot));
}

void slotCommand(const RetailTestCommands::Context& ctx)
{
	registerSlot(ctx, false);
}

void slotAttackCommand(const RetailTestCommands::Context& ctx)
{
	registerSlot(ctx, true);
}

void reportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_sceneId;
	std::size_t damaged = 0;

	if (path)
	{
		FILE* out = std::fopen(path, "a");
		if (out)
		{
			for (const DamageSlot& slot : s_slots)
			{
				const std::string key = slot.targetTemplate + ":" + slot.attackerTemplate;
				if (slot.hitCount > 0)
				{
					++damaged;
					std::fprintf(out, "%s\tdamage\t%s\tresult\tdamage\n", sid.c_str(), key.c_str());
					std::fprintf(out, "%s\tdamage\t%s\ttotal_damage\t%.6g\n", sid.c_str(), key.c_str(), slot.totalDamage);
					std::fprintf(out, "%s\tdamage\t%s\thit_frames\t%u\n", sid.c_str(), key.c_str(), slot.hitCount);
					std::fprintf(out, "%s\tdamage\t%s\tfirst_hit_frame\t%u\n", sid.c_str(), key.c_str(), slot.firstHitFrame);
					std::fprintf(out, "%s\tdamage\t%s\tdistance_at_first_hit\t%.4g\n", sid.c_str(), key.c_str(), slot.distanceAtFirstHit);
					std::fprintf(out, "%s\tdamage\t%s\thit1_after\t%.6g\n", sid.c_str(), key.c_str(), slot.hit1After);
				}
				else
				{
					std::fprintf(out, "%s\tdamage\t%s\tresult\tno damage seen\n", sid.c_str(), key.c_str());
					std::fprintf(out, "%s\tdamage\t%s\ttotal_damage\t0\n", sid.c_str(), key.c_str());
				}
			}
			std::fflush(out);
			std::fclose(out);
		}
	}

	std::fprintf(stderr, "TEST measured-damage %s slots=%zu damaged=%zu\n", sid.c_str(), s_slots.size(), damaged);
	std::fflush(stderr);
}
}
#endif

namespace RetailTestCommands
{
void resetMeasuredDamageWatch()
{
#if !RTS_GENERALS
	clearState();
#endif
}

void runMeasuredDamageWatch(unsigned int frame)
{
#if !RTS_GENERALS
	if (!s_watching || !TheGameLogic)
		return;
	const unsigned int stride = LOGICFRAMES_PER_SECOND >= 5 ? static_cast<unsigned int>(LOGICFRAMES_PER_SECOND / 5) : 1u;
	if (frame % stride != 0)
		return;
	for (DamageSlot& slot : s_slots)
	{
		if (slot.targetId == INVALID_ID)
			continue;
		Object* target = TheGameLogic->findObjectByID(slot.targetId);
		Real curHealth = 0.0f;
		if (target && !target->isEffectivelyDead() && target->getBodyModule())
		{
			curHealth = target->getBodyModule()->getHealth();
			if (target->getPosition())
				slot.targetPos = *target->getPosition();
		}
		if (curHealth < slot.prevHealth - 1e-4f)
		{
			slot.totalDamage += (slot.prevHealth - curHealth);
			++slot.hitCount;
			if (slot.firstHitFrame == 0)
			{
				slot.firstHitFrame = frame;
				slot.hit1After = curHealth;
				Real bestDist = -1.0f;
				for (ObjectID aid : slot.attackerIds)
				{
					Object* attacker = TheGameLogic->findObjectByID(aid);
					if (attacker && !attacker->isEffectivelyDead() && attacker->getPosition())
					{
						const Real d = dist2D(*attacker->getPosition(), slot.targetPos);
						if (bestDist < 0.0f || d < bestDist)
							bestDist = d;
					}
				}
				if (bestDist >= 0.0f)
					slot.distanceAtFirstHit = bestDist;
			}
			slot.prevHealth = curHealth;
		}
		else if (curHealth > slot.prevHealth)
		{
			slot.prevHealth = curHealth;
		}
	}
#else
	(void)frame;
#endif
}

void registerRetailMeasuredDamageTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-damage-watch", watchCommand);
	registerAction("measured-damage-slot", slotCommand);
	registerAction("measured-damage-slot-attack", slotAttackCommand);
	registerAction("measured-damage-report", reportCommand);
#endif
}
}
