#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"

namespace
{
struct HitSample
{
	UnsignedInt frame = 0;
	Real amount = 0.0f;
	Real distance = 0.0f;
};

struct ExperienceSample
{
	ObjectID id = INVALID_ID;
	std::string templateName;
	Real before = 0.0f;
	Real after = 0.0f;
};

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
	std::vector<HitSample> hits;
	std::string reportKey;
	UnsignedInt orderFrame = 0;
	std::vector<ExperienceSample> experience;
	UnsignedInt deathFrame = 0;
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
	for (ObjectID attackerId : slot.attackerIds)
	{
		const Object* attacker = TheGameLogic->findObjectByID(attackerId);
		if (attacker && attacker->getExperienceTracker())
			slot.experience.push_back({attackerId, attacker->getTemplate()->getName().str(),
				attacker->getExperienceTracker()->getRetailExperience(), 0.0f});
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

void slotKeyCommand(const RetailTestCommands::Context& ctx)
{
	if (s_slots.empty() || !ctx.argument)
		return;
	s_slots.back().reportKey = ctx.argument;
	s_slots.back().orderFrame = static_cast<UnsignedInt>(ctx.ordinal);
}

Real median(std::vector<Real> values)
{
	std::sort(values.begin(), values.end());
	const std::size_t half = values.size() / 2;
	return values.size() % 2 ? values[half] : (values[half - 1] + values[half]) * 0.5f;
}

std::string reportKeyOf(const DamageSlot& slot)
{
	return slot.reportKey.empty() ? slot.targetTemplate + ":" + slot.attackerTemplate : slot.reportKey;
}

template<typename Writer>
void writeRows(const RetailTestCommands::Context& ctx, const char* label, Writer writer)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_sceneId;
	if (path)
	{
		if (FILE* out = std::fopen(path, "a"))
		{
			writer(out, sid.c_str());
			std::fclose(out);
		}
	}
	std::fprintf(stderr, "TEST measured-%s %s slots=%zu\n", label, sid.c_str(), s_slots.size());
	std::fflush(stderr);
}

void weaponReportCommand(const RetailTestCommands::Context& ctx)
{
	writeRows(ctx, "weapon", [](FILE* out, const char* sid)
	{
		for (const DamageSlot& slot : s_slots)
		{
			const std::string key = reportKeyOf(slot);
			std::fprintf(out, "%s\tweapon-timing\t%s\thits\t%zu\n", sid, key.c_str(), slot.hits.size());
			if (slot.hits.empty())
				continue;
			std::vector<Real> amounts;
			std::vector<Real> intervals;
			Real maxDistance = 0.0f;
			for (std::size_t i = 0; i < slot.hits.size(); ++i)
			{
				amounts.push_back(slot.hits[i].amount);
				maxDistance = std::max(maxDistance, slot.hits[i].distance);
				if (i > 0)
					intervals.push_back(static_cast<Real>(slot.hits[i].frame - slot.hits[i - 1].frame));
			}
			std::fprintf(out, "%s\tweapon-timing\t%s\tfirst_hit_frame\t%u\n", sid, key.c_str(), slot.hits.front().frame);
			std::fprintf(out, "%s\tweapon-timing\t%s\tmax_hit_distance\t%.4g\n", sid, key.c_str(), maxDistance);
			std::fprintf(out, "%s\tweapon-timing\t%s\tdamage_per_hit_median\t%.6g\n", sid, key.c_str(), median(amounts));
			std::fprintf(out, "%s\tweapon-timing\t%s\tdamage_per_hit_max\t%.6g\n", sid, key.c_str(), *std::max_element(amounts.begin(), amounts.end()));
			if (intervals.empty())
				continue;
			std::fprintf(out, "%s\tweapon-timing\t%s\tinterval_frames_median\t%.6g\n", sid, key.c_str(), median(intervals));
			std::fprintf(out, "%s\tweapon-timing\t%s\tinterval_frames_min\t%.6g\n", sid, key.c_str(), *std::min_element(intervals.begin(), intervals.end()));
		}
	});
}

void crushReportCommand(const RetailTestCommands::Context& ctx)
{
	writeRows(ctx, "crush", [](FILE* out, const char* sid)
	{
		for (const DamageSlot& slot : s_slots)
		{
			const std::string key = reportKeyOf(slot);
			const char* result = "no damage while passing";
			if (slot.hitCount > 0)
				result = slot.firstHitFrame < slot.orderFrame ? "not testable (attacked before the order)" : "crushed or hit while passing";
			std::fprintf(out, "%s\tcrush\t%s\tresult\t%s\n", sid, key.c_str(), result);
			std::fprintf(out, "%s\tcrush\t%s\ttotal_damage\t%.6g\n", sid, key.c_str(), slot.totalDamage);
			if (slot.hitCount > 0)
				std::fprintf(out, "%s\tcrush\t%s\tframes_after_order\t%d\n", sid, key.c_str(),
					static_cast<Int>(slot.firstHitFrame) - static_cast<Int>(slot.orderFrame));
		}
	});
}

void experienceReportCommand(const RetailTestCommands::Context& ctx)
{
	writeRows(ctx, "xp", [](FILE* out, const char* sid)
	{
		for (const DamageSlot& slot : s_slots)
		{
			std::vector<std::string> names;
			for (const ExperienceSample& sample : slot.experience)
				if (std::find(names.begin(), names.end(), sample.templateName) == names.end())
					names.push_back(sample.templateName);
			for (const std::string& name : names)
			{
				const ExperienceSample* shown = nullptr;
				std::size_t credited = 0;
				for (const ExperienceSample& sample : slot.experience)
				{
					if (sample.templateName != name || slot.deathFrame == 0)
						continue;
					if (sample.after != sample.before)
					{
						++credited;
						if (!shown || shown->after == shown->before)
							shown = &sample;
					}
					else if (!shown)
						shown = &sample;
				}
				if (!shown)
					continue;
				const std::string key = slot.targetTemplate + ":" + name;
				std::fprintf(out, "%s\txp\t%s\txp_before\t%.6g\n", sid, key.c_str(), shown->before);
				std::fprintf(out, "%s\txp\t%s\txp_after\t%.6g\n", sid, key.c_str(), shown->after);
				std::fprintf(out, "%s\txp\t%s\txp_gain\t%.6g\n", sid, key.c_str(), shown->after - shown->before);
				std::fprintf(out, "%s\txp\t%s\tobjects_credited\t%zu\n", sid, key.c_str(), credited);
				std::fprintf(out, "%s\txp\t%s\tframe\t%u\n", sid, key.c_str(), slot.deathFrame);
			}
		}
	});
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

namespace RetailTestCommands
{
void resetMeasuredDamageWatch()
{
	clearState();
}

void runMeasuredDamageWatch(unsigned int frame)
{
	if (!s_watching || !TheGameLogic)
		return;
	for (DamageSlot& slot : s_slots)
	{
		if (slot.targetId == INVALID_ID)
			continue;
		Object* target = TheGameLogic->findObjectByID(slot.targetId);
		const Bool dead = !target || target->isEffectivelyDead();
		if (slot.deathFrame != 0 && frame == slot.deathFrame + 1)
		{
			for (ExperienceSample& sample : slot.experience)
			{
				const Object* attacker = TheGameLogic->findObjectByID(sample.id);
				sample.after = attacker && attacker->getExperienceTracker()
					? attacker->getExperienceTracker()->getRetailExperience() : sample.before;
			}
		}
		if (dead && slot.deathFrame == 0)
			slot.deathFrame = frame;
		Real curHealth = 0.0f;
		if (target && !target->isEffectivelyDead() && target->getBodyModule())
		{
			curHealth = target->getBodyModule()->getHealth();
			if (target->getPosition())
				slot.targetPos = *target->getPosition();
		}
		if (curHealth < slot.prevHealth - 1e-4f)
		{
			const Real amount = slot.prevHealth - curHealth;
			slot.totalDamage += amount;
			++slot.hitCount;
			Real nearest = -1.0f;
			for (ObjectID aid : slot.attackerIds)
			{
				Object* attacker = TheGameLogic->findObjectByID(aid);
				if (attacker && !attacker->isEffectivelyDead() && attacker->getPosition())
				{
					const Real d = dist2D(*attacker->getPosition(), slot.targetPos);
					if (nearest < 0.0f || d < nearest)
						nearest = d;
				}
			}
			slot.hits.push_back({frame, amount, std::max(nearest, 0.0f)});
			if (slot.firstHitFrame == 0)
			{
				slot.firstHitFrame = frame;
				slot.hit1After = curHealth;
				if (nearest >= 0.0f)
					slot.distanceAtFirstHit = nearest;
			}
			slot.prevHealth = curHealth;
		}
		else if (curHealth > slot.prevHealth)
		{
			slot.prevHealth = curHealth;
		}
	}
}

void registerRetailMeasuredDamageTestCommands()
{
	registerAction("measured-damage-watch", watchCommand);
	registerAction("measured-damage-slot", slotCommand);
	registerAction("measured-damage-slot-attack", slotAttackCommand);
	registerAction("measured-damage-report", reportCommand);
	registerAction("measured-slot-key", slotKeyCommand);
	registerAction("measured-weapon-report", weaponReportCommand);
	registerAction("measured-crush-report", crushReportCommand);
	registerAction("measured-xp-report", experienceReportCommand);
}
}
