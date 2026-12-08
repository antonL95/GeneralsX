#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Common/LogicRate.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

#if !RTS_GENERALS
namespace
{
struct MoveSample
{
	UnsignedInt frame = 0;
	Real dist = 0.0f;
};

struct MoveSlot
{
	std::string templateName;
	ObjectID objectId = INVALID_ID;
	Coord3D startAnchor = {0.0f, 0.0f, 0.0f};
	Coord3D lastSamplePos = {0.0f, 0.0f, 0.0f};
	Coord3D finalPos = {0.0f, 0.0f, 0.0f};
	Real finalHeading = 0.0f;
	UnsignedInt orderFrame = 0;
	bool hasLastSample = false;
	bool hasFinal = false;
	std::vector<MoveSample> movingSteps;
};

struct ChargeState
{
	bool active = false;
	std::string sceneId;
	std::string attackerMember;
	std::string targetMember;
	std::string key;
	std::set<ObjectID> seenRiders;
	std::set<ObjectID> seenFoot;
	std::map<ObjectID, Real> footHealth;
	bool hasFirstFootDamage = false;
	UnsignedInt firstFootDamageFrame = 0;
};

struct SwoopHitRecord
{
	UnsignedInt frame = 0;
	Real damage = 0.0f;
	Real planarDist = 0.0f;
	Real z = 0.0f;
};

struct SwoopState
{
	bool active = false;
	std::string sceneId;
	std::string kind;
	std::string attackerTemplate;
	std::string targetTemplate;
	std::string key;
	ObjectID attackerId = INVALID_ID;
	ObjectID targetId = INVALID_ID;
	bool hasPrevHealth = false;
	Real prevHealth = 0.0f;
	std::vector<SwoopHitRecord> hits;
};

bool s_moveWatching = false;
std::string s_moveSceneId;
std::vector<MoveSlot> s_moveSlots;
ChargeState s_charge;
SwoopState s_swoop;

const char* measuredRowsPath()
{
	const char* path = std::getenv("GENERALSX_MEASURED_ROWS");
	return (path && *path) ? path : nullptr;
}

Real dist2D(const Coord3D& a, const Coord3D& b)
{
	const Real dx = a.x - b.x;
	const Real dy = a.y - b.y;
	return std::sqrt(dx * dx + dy * dy);
}

std::vector<std::string> splitPipe(const char* raw)
{
	std::vector<std::string> parts;
	if (!raw)
		return parts;
	std::string s(raw);
	std::size_t start = 0;
	while (start <= s.size())
	{
		std::size_t pos = s.find('|', start);
		if (pos == std::string::npos)
			pos = s.size();
		parts.push_back(s.substr(start, pos - start));
		start = pos + 1;
	}
	return parts;
}

Real medianOf(std::vector<Real>& values)
{
	if (values.empty())
		return 0.0f;
	std::sort(values.begin(), values.end());
	const std::size_t n = values.size();
	if ((n % 2) == 1)
		return values[n / 2];
	return 0.5f * (values[n / 2 - 1] + values[n / 2]);
}

void clearAllState()
{
	s_moveWatching = false;
	s_moveSceneId.clear();
	s_moveSlots.clear();
	s_charge = ChargeState{};
	s_swoop = SwoopState{};
}

void moveWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_moveWatching = true;
	s_moveSceneId = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : "speed";
	s_moveSlots.clear();
}

void moveOrderCommand(const RetailTestCommands::Context& ctx)
{
	if (!s_moveWatching || !TheGameLogic || !ctx.player || !ctx.targetName || !*ctx.targetName)
		return;
	float x0 = 0.0f;
	float y0 = 0.0f;
	if (!ctx.argument || std::sscanf(ctx.argument, "%f,%f", &x0, &y0) != 2)
		return;

	Coord3D anchor;
	anchor.set(x0, y0, 0.0f);
	Object* best = nullptr;
	Real bestDist = 301.0f;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player || !obj->getTemplate() || !obj->getPosition())
			continue;
		if (obj->getTemplate()->getName().compareNoCase(ctx.targetName) != 0)
			continue;
		const Real d = dist2D(*obj->getPosition(), anchor);
		if (d < bestDist)
		{
			bestDist = d;
			best = obj;
		}
	}

	MoveSlot slot;
	slot.templateName = ctx.targetName;
	slot.orderFrame = ctx.frame;
	if (best && best->getPosition())
	{
		slot.objectId = best->getID();
		slot.startAnchor = *best->getPosition();
		slot.lastSamplePos = *best->getPosition();
		slot.finalPos = *best->getPosition();
		slot.finalHeading = best->getOrientation();
		slot.hasLastSample = true;
		slot.hasFinal = true;

		if (TheMessageStream)
		{
			Coord3D dest = ctx.position;
			if (TheTerrainLogic)
				dest.z = TheTerrainLogic->getGroundHeight(dest.x, dest.y);
			const PlayerIndex playerIndex = ctx.player->getPlayerIndex();
			GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
			select->friend_setPlayerIndex(playerIndex);
			select->appendBooleanArgument(TRUE);
			select->appendObjectIDArgument(best->getID());
			GameMessage* move = TheMessageStream->appendMessage(GameMessage::MSG_DO_MOVETO);
			move->friend_setPlayerIndex(playerIndex);
			move->appendLocationArgument(dest);
		}
	}
	s_moveSlots.push_back(std::move(slot));
}

void moveReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_moveSceneId;
	FILE* out = path ? std::fopen(path, "a") : nullptr;

	for (const MoveSlot& slot : s_moveSlots)
	{
		if (!slot.hasFinal)
		{
			if (out)
				std::fprintf(out, "%s\tspeed\t%s\tmoved\t0\n", sid.c_str(), slot.templateName.c_str());
			continue;
		}
		const Real moved = dist2D(slot.finalPos, slot.startAnchor);
		if (out)
			std::fprintf(out, "%s\tspeed\t%s\tmoved\t%.1f\n", sid.c_str(), slot.templateName.c_str(), moved);
		if (slot.movingSteps.empty())
			continue;

		const UnsignedInt startFrame = slot.movingSteps.front().frame;
		Real maxStep = 0.0f;
		for (const MoveSample& sample : slot.movingSteps)
		{
			if (sample.dist > maxStep)
				maxStep = sample.dist;
		}
		std::vector<Real> core;
		for (const MoveSample& sample : slot.movingSteps)
		{
			if (sample.dist >= 0.9f * maxStep)
				core.push_back(sample.dist);
		}
		const Real steady = medianOf(core);
		UnsignedInt fullFrame = startFrame;
		for (const MoveSample& sample : slot.movingSteps)
		{
			if (sample.dist >= 0.9f * steady)
			{
				fullFrame = sample.frame;
				break;
			}
		}
		const UnsignedInt framesToFull = fullFrame >= startFrame ? (fullFrame - startFrame) : 0;
		if (out)
		{
			std::fprintf(out, "%s\tspeed\t%s\tframes_to_full\t%u\n", sid.c_str(), slot.templateName.c_str(), framesToFull);
			std::fprintf(out, "%s\tspeed\t%s\tfinal_heading\t%.4f\n", sid.c_str(), slot.templateName.c_str(), slot.finalHeading);
			std::fprintf(out, "%s\tspeed\t%s\tsteady_speed\t%.3f\n", sid.c_str(), slot.templateName.c_str(), steady);
			std::fprintf(out, "%s\tspeed\t%s\tmax_step\t%.3f\n", sid.c_str(), slot.templateName.c_str(), maxStep);
		}
	}
	if (out)
		std::fclose(out);
	s_moveWatching = false;
}

void chargeWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_charge = ChargeState{};
	const std::vector<std::string> parts = splitPipe(ctx.argument);
	if (parts.size() < 4)
		return;
	s_charge.active = true;
	s_charge.sceneId = parts[0];
	s_charge.attackerMember = parts[1];
	s_charge.targetMember = parts[2];
	s_charge.key = parts[3];
}

void chargeOrderCommand(const RetailTestCommands::Context& ctx)
{
	if (!TheGameLogic || !ctx.player || !ctx.targetName || !*ctx.targetName || !ctx.argument || !*ctx.argument)
		return;
	const std::vector<std::string> parts = splitPipe(ctx.argument);
	if (parts.size() < 2)
		return;
	const std::string& targetTemplate = parts[0];
	float x0 = 0.0f;
	float y0 = 0.0f;
	if (std::sscanf(parts[1].c_str(), "%f,%f", &x0, &y0) != 2)
		return;

	Coord3D attackerAnchor;
	attackerAnchor.set(x0, y0, 0.0f);
	Object* bestAttacker = nullptr;
	Real bestAttackerDist = 351.0f;
	Object* bestTarget = nullptr;
	Real bestTargetDist = 351.0f;

	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || !obj->getTemplate() || !obj->getPosition())
			continue;
		if (obj->getControllingPlayer() == ctx.player)
		{
			if (obj->getTemplate()->getName().compareNoCase(ctx.targetName) == 0)
			{
				const Real d = dist2D(*obj->getPosition(), attackerAnchor);
				if (d < bestAttackerDist)
				{
					bestAttackerDist = d;
					bestAttacker = obj;
				}
			}
		}
		else
		{
			if (obj->getTemplate()->getName().compareNoCase(targetTemplate.c_str()) == 0)
			{
				const Real d = dist2D(*obj->getPosition(), ctx.position);
				if (d < bestTargetDist)
				{
					bestTargetDist = d;
					bestTarget = obj;
				}
			}
		}
	}

	if (bestAttacker && bestTarget && TheMessageStream)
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

void chargeReportCommand(const RetailTestCommands::Context& ctx)
{
	if (!TheGameLogic)
		return;
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_charge.sceneId;
	std::size_t ridersAlive = 0;
	std::size_t footAlive = 0;

	for (ObjectID id : s_charge.seenRiders)
	{
		Object* obj = TheGameLogic->findObjectByID(id);
		if (obj && !obj->isEffectivelyDead())
			++ridersAlive;
	}
	for (ObjectID id : s_charge.seenFoot)
	{
		Object* obj = TheGameLogic->findObjectByID(id);
		if (obj && !obj->isEffectivelyDead())
			++footAlive;
	}

	const std::size_t ridersTotal = s_charge.seenRiders.size();
	const std::size_t footTotal = s_charge.seenFoot.size();
	const std::size_t ridersGone = ridersTotal - ridersAlive;
	const std::size_t footGone = footTotal - footAlive;

	if (path)
	{
		FILE* out = std::fopen(path, "a");
		if (out)
		{
			if (s_charge.hasFirstFootDamage)
				std::fprintf(out, "%s\tcharge\t%s\tfirst_foot_damage_frame\t%u\n",
					sid.c_str(), s_charge.key.c_str(), s_charge.firstFootDamageFrame);
			std::fprintf(out, "%s\tcharge\t%s\tfoot_members\t%zu\n", sid.c_str(), s_charge.key.c_str(), footTotal);
			std::fprintf(out, "%s\tcharge\t%s\tfoot_gone\t%zu\n", sid.c_str(), s_charge.key.c_str(), footGone);
			std::fprintf(out, "%s\tcharge\t%s\triders\t%zu\n", sid.c_str(), s_charge.key.c_str(), ridersTotal);
			std::fprintf(out, "%s\tcharge\t%s\triders_gone\t%zu\n", sid.c_str(), s_charge.key.c_str(), ridersGone);
			std::fclose(out);
		}
	}
	s_charge.active = false;
}

void swoopWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_swoop = SwoopState{};
	const std::vector<std::string> parts = splitPipe(ctx.argument);
	if (parts.size() < 5)
		return;
	s_swoop.active = true;
	s_swoop.sceneId = parts[0];
	s_swoop.kind = parts[1];
	s_swoop.attackerTemplate = parts[2];
	s_swoop.targetTemplate = parts[3];
	s_swoop.key = parts[4];
}

void swoopReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_swoop.sceneId;
	if (path)
	{
		FILE* out = std::fopen(path, "a");
		if (out)
		{
			std::fprintf(out, "%s\t%s\t%s\thits\t%zu\n",
				sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), s_swoop.hits.size());
			if (!s_swoop.hits.empty())
			{
				const SwoopHitRecord& first = s_swoop.hits.front();
				std::fprintf(out, "%s\t%s\t%s\tfirst_hit_frame\t%u\n",
					sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), first.frame);
				std::fprintf(out, "%s\t%s\t%s\tfirst_hit_distance\t%.2f\n",
					sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), first.planarDist);
				std::fprintf(out, "%s\t%s\t%s\tfirst_hit_z\t%.2f\n",
					sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), first.z);
				std::fprintf(out, "%s\t%s\t%s\tdamage_per_hit\t%.1f\n",
					sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), first.damage);
				if (s_swoop.hits.size() >= 2)
				{
					std::vector<Real> periods;
					for (std::size_t i = 1; i < s_swoop.hits.size(); ++i)
						periods.push_back(static_cast<Real>(s_swoop.hits[i].frame - s_swoop.hits[i - 1].frame));
					const UnsignedInt medPeriod = static_cast<UnsignedInt>(std::lround(medianOf(periods)));
					std::fprintf(out, "%s\t%s\t%s\thit_period\t%u\n",
						sid.c_str(), s_swoop.kind.c_str(), s_swoop.key.c_str(), medPeriod);
				}
			}
			std::fclose(out);
		}
	}
	s_swoop.active = false;
}
}
#endif

namespace RetailTestCommands
{
void runMeasuredMovementWatch(unsigned int frame)
{
#if !RTS_GENERALS
	if (!TheGameLogic)
		return;

	if (s_moveWatching && !s_moveSlots.empty())
	{
		const UnsignedInt tickFrames = static_cast<UnsignedInt>(std::max(1, LogicRate::framesPerSecond() / 5));
		if ((frame % tickFrames) == 0)
		{
			for (MoveSlot& slot : s_moveSlots)
			{
				if (slot.objectId == INVALID_ID || frame <= slot.orderFrame)
					continue;
				Object* obj = TheGameLogic->findObjectByID(slot.objectId);
				if (!obj || obj->isEffectivelyDead() || !obj->getPosition())
					continue;
				const Coord3D pos = *obj->getPosition();
				if (slot.hasLastSample)
				{
					const Real step = dist2D(pos, slot.lastSamplePos);
					if (step > 0.01f)
						slot.movingSteps.push_back({frame, step});
				}
				slot.lastSamplePos = pos;
				slot.finalPos = pos;
				slot.finalHeading = obj->getOrientation();
				slot.hasLastSample = true;
				slot.hasFinal = true;
			}
		}
	}

	if (s_charge.active)
	{
		for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
		{
			if (!obj->getTemplate())
				continue;
			const ObjectID id = obj->getID();
			if (obj->getTemplate()->getName().compareNoCase(s_charge.attackerMember.c_str()) == 0)
			{
				if (!obj->isEffectivelyDead())
					s_charge.seenRiders.insert(id);
			}
			else if (obj->getTemplate()->getName().compareNoCase(s_charge.targetMember.c_str()) == 0)
			{
				const BodyModuleInterface* body = obj->getBodyModule();
				const Real health = (!obj->isEffectivelyDead() && body) ? body->getHealth() : 0.0f;
				if (!obj->isEffectivelyDead())
					s_charge.seenFoot.insert(id);
				auto it = s_charge.footHealth.find(id);
				if (it != s_charge.footHealth.end() && health < it->second - 0.001f)
				{
					if (!s_charge.hasFirstFootDamage)
					{
						s_charge.hasFirstFootDamage = true;
						s_charge.firstFootDamageFrame = frame;
					}
				}
				s_charge.footHealth[id] = health;
			}
		}
		if (!s_charge.hasFirstFootDamage)
		{
			for (ObjectID id : s_charge.seenFoot)
			{
				Object* obj = TheGameLogic->findObjectByID(id);
				if (!obj || obj->isEffectivelyDead())
				{
					s_charge.hasFirstFootDamage = true;
					s_charge.firstFootDamageFrame = frame;
					break;
				}
			}
		}
	}

	if (s_swoop.active)
	{
		if (s_swoop.attackerId == INVALID_ID || s_swoop.targetId == INVALID_ID)
		{
			for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			{
				if (obj->isEffectivelyDead() || !obj->getTemplate())
					continue;
				if (s_swoop.attackerId == INVALID_ID &&
					obj->getTemplate()->getName().compareNoCase(s_swoop.attackerTemplate.c_str()) == 0)
					s_swoop.attackerId = obj->getID();
				else if (s_swoop.targetId == INVALID_ID &&
					obj->getTemplate()->getName().compareNoCase(s_swoop.targetTemplate.c_str()) == 0)
					s_swoop.targetId = obj->getID();
			}
		}
		if (s_swoop.targetId != INVALID_ID)
		{
			Object* target = TheGameLogic->findObjectByID(s_swoop.targetId);
			Object* attacker = s_swoop.attackerId != INVALID_ID ? TheGameLogic->findObjectByID(s_swoop.attackerId) : nullptr;
			const Real curHealth = (target && !target->isEffectivelyDead() && target->getBodyModule())
				? target->getBodyModule()->getHealth() : 0.0f;
			if (s_swoop.hasPrevHealth && curHealth < s_swoop.prevHealth - 0.001f)
			{
				Real planarDist = 0.0f;
				Real z = 0.0f;
				if (attacker && attacker->getPosition())
				{
					z = attacker->getPosition()->z;
					if (target && target->getPosition())
						planarDist = dist2D(*attacker->getPosition(), *target->getPosition());
				}
				s_swoop.hits.push_back({frame, s_swoop.prevHealth - curHealth, planarDist, z});
			}
			s_swoop.prevHealth = curHealth;
			s_swoop.hasPrevHealth = true;
		}
	}
#else
	(void)frame;
#endif
}

void resetMeasuredMovementWatch()
{
#if !RTS_GENERALS
	clearAllState();
#endif
}

void registerRetailMeasuredMovementTestCommands()
{
#if !RTS_GENERALS
	registerAction("measured-move-watch", moveWatchCommand);
	registerAction("measured-move-order", moveOrderCommand);
	registerAction("measured-move-report", moveReportCommand);
	registerAction("measured-charge-watch", chargeWatchCommand);
	registerAction("measured-charge-order", chargeOrderCommand);
	registerAction("measured-charge-report", chargeReportCommand);
	registerAction("measured-swoop-watch", swoopWatchCommand);
	registerAction("measured-swoop-report", swoopReportCommand);
#endif
}
}
