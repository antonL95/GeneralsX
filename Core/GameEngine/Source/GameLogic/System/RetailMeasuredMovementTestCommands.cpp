#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "Common/LogicRate.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/AI.h"
#include "GameLogic/MeasuredTraceRules.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"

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

constexpr UnsignedInt CHOKE_ORDER_FRAME = 40;
constexpr Real TRACE_GROUP_RADIUS = 150.0f;
constexpr Real TRACE_MOVING_STEP = 0.05f;
constexpr Real TRACE_TURNING_STEP = 0.01f;
constexpr Real CHOKE_ARRIVE_RADIUS = 60.0f;
constexpr Real SPREAD_SETTLED_BAND = 3.0f;

struct TraceSample
{
	UnsignedInt frame = 0;
	Real x = 0.0f;
	Real y = 0.0f;
	Real heading = 0.0f;
};

struct TraceSpread
{
	Real maximum = 0.0f;
	Real mean = 0.0f;
};

struct TraceLeg
{
	UnsignedInt orderFrame = 0;
	Coord3D target = {0.0f, 0.0f, 0.0f};
};

struct TraceUnit
{
	std::string templateName;
	Int slot = 0;
	Coord3D anchor = {0.0f, 0.0f, 0.0f};
	ObjectID objectId = INVALID_ID;
	bool followsAfterDeath = false;
	std::vector<TraceSample> samples;
	std::vector<ObjectID> members;
	std::map<UnsignedInt, TraceSpread> spreads;
	std::vector<TraceLeg> legs;
};

struct TraceState
{
	bool active = false;
	std::string sceneId;
	std::string kind;
	Real wallY = 0.0f;
	std::string keySuffix;
	std::vector<TraceUnit> units;
};

bool s_moveWatching = false;
std::string s_moveSceneId;
std::vector<MoveSlot> s_moveSlots;
ChargeState s_charge;
SwoopState s_swoop;
TraceState s_trace;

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
	s_trace = TraceState{};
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

TraceUnit* findTraceUnit(Int slot)
{
	for (TraceUnit& unit : s_trace.units)
	{
		if (unit.slot == slot)
			return &unit;
	}
	return nullptr;
}

bool skippedFromGroups(const AsciiString& name)
{
	static const char* const parts[] = {"Porter", "SpellBook", "Fortress", "Pad", "Beacon", "Dove",
		"CommandPoint", "global", "Retreat", "Creep", "Sworn", "PvPMode", "Citadel", "WorkerNoSelect"};
	if (name.compare("Bat") == 0)
		return true;
	for (const char* part : parts)
	{
		if (std::strstr(name.str(), part))
			return true;
	}
	return false;
}

bool traceSpreadOf(const TraceUnit& unit, TraceSpread& spread)
{
	std::vector<Coord3D> points;
	for (ObjectID id : unit.members)
	{
		const Object* member = TheGameLogic->findObjectByID(id);
		if (member && !member->isEffectivelyDead())
			points.push_back(*member->getPosition());
	}
	if (points.size() < 2)
		return false;
	Coord3D centre = {0.0f, 0.0f, 0.0f};
	for (const Coord3D& point : points)
	{
		centre.x += point.x;
		centre.y += point.y;
	}
	centre.x /= static_cast<Real>(points.size());
	centre.y /= static_cast<Real>(points.size());
	Real total = 0.0f;
	spread.maximum = 0.0f;
	for (const Coord3D& point : points)
	{
		const Real d = dist2D(point, centre);
		total += d;
		spread.maximum = std::max(spread.maximum, d);
	}
	spread.mean = total / static_cast<Real>(points.size());
	return true;
}

void sampleTrace(UnsignedInt frame)
{
	for (TraceUnit& unit : s_trace.units)
	{
		const Object* object = TheGameLogic->findObjectByID(unit.objectId);
		if (!object || !MeasuredTraceRules::isTracked(object->isDestroyed() != FALSE, object->isEffectivelyDead() != FALSE, unit.followsAfterDeath))
			continue;
		const Coord3D* position = object->getPosition();
		unit.samples.push_back({frame, position->x, position->y, object->getOrientation()});
		TraceSpread spread;
		if (traceSpreadOf(unit, spread))
			unit.spreads[frame] = spread;
	}
}

void traceWatchCommand(const RetailTestCommands::Context& ctx)
{
	s_trace = TraceState{};
	const std::vector<std::string> parts = splitPipe(ctx.argument);
	if (parts.size() < 2)
		return;
	s_trace.active = true;
	s_trace.sceneId = parts[0];
	s_trace.kind = parts[1];
	if (parts.size() > 2)
		s_trace.wallY = static_cast<Real>(std::atof(parts[2].c_str()));
	if (parts.size() > 3)
		s_trace.keySuffix = parts[3];
}

void traceUnitCommand(const RetailTestCommands::Context& ctx)
{
	if (!s_trace.active || !TheGameLogic || !ctx.player || !ctx.targetName || !ctx.argument)
		return;
	float x = 0.0f;
	float y = 0.0f;
	char mark[16] = "";
	const int read = std::sscanf(ctx.argument, "%f,%f,%15s", &x, &y, mark);
	if (read < 2)
		return;
	TraceUnit unit;
	unit.followsAfterDeath = std::strcmp(mark, "after-death") == 0;
	if (read == 3 && !unit.followsAfterDeath)
	{
		std::fprintf(stderr, "measured-trace-unit: unknown mark '%s'\n", mark);
		return;
	}
	unit.templateName = ctx.targetName;
	unit.slot = ctx.ordinal;
	unit.anchor.set(x, y, 0.0f);
	const Real reach = TRACE_GROUP_RADIUS * 2.0f;
	MeasuredTraceRules::Candidate best{reach, true};
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!MeasuredTraceRules::isTracked(obj->isDestroyed() != FALSE, obj->isEffectivelyDead() != FALSE, unit.followsAfterDeath) ||
			obj->getControllingPlayer() != ctx.player || obj->getTemplate()->getName().compareNoCase(ctx.targetName) != 0)
			continue;
		const MeasuredTraceRules::Candidate candidate{dist2D(*obj->getPosition(), unit.anchor), obj->isEffectivelyDead() != FALSE};
		if (candidate.distance < reach && MeasuredTraceRules::isBetterMatch(candidate, best))
		{
			best = candidate;
			unit.objectId = obj->getID();
		}
	}
	s_trace.units.push_back(std::move(unit));
}

void traceGroupCommand(const RetailTestCommands::Context& ctx)
{
	if (!s_trace.active || !TheGameLogic || !ctx.player)
		return;
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->isEffectivelyDead() || obj->getControllingPlayer() != ctx.player ||
			skippedFromGroups(obj->getTemplate()->getName()))
			continue;
		TraceUnit* nearest = nullptr;
		Real bestDist = TRACE_GROUP_RADIUS;
		for (TraceUnit& unit : s_trace.units)
		{
			const Real d = dist2D(*obj->getPosition(), unit.anchor);
			if (d < bestDist)
			{
				bestDist = d;
				nearest = &unit;
			}
		}
		if (nearest)
			nearest->members.push_back(obj->getID());
	}
}

bool parseLegOrderSource(const char* text, CommandSourceType& source)
{
	if (std::strcmp(text, "player") == 0)
		source = CMD_FROM_PLAYER;
	else if (std::strcmp(text, "script") == 0)
		source = CMD_FROM_SCRIPT;
	else
		return false;
	return true;
}

void traceLegCommand(const RetailTestCommands::Context& ctx)
{
	TraceUnit* unit = s_trace.active ? findTraceUnit(ctx.ordinal) : nullptr;
	if (!unit || !TheGameLogic || !ctx.player || !TheMessageStream)
		return;
	CommandSourceType source = CMD_FROM_PLAYER;
	if (!ctx.argument || !parseLegOrderSource(ctx.argument, source))
	{
		std::fprintf(stderr, "measured-trace-leg: order source must be player or script, got '%s'\n", ctx.argument ? ctx.argument : "");
		return;
	}
	Coord3D destination = ctx.position;
	if (TheTerrainLogic)
		destination.z = TheTerrainLogic->getGroundHeight(destination.x, destination.y);
	unit->legs.push_back({ctx.frame, destination});
	const Object* object = TheGameLogic->findObjectByID(unit->objectId);
	if (!object || object->isEffectivelyDead())
		return;
	if (source == CMD_FROM_SCRIPT)
	{
		AIGroupPtr group = TheAI->createGroup();
		if (!group)
			return;
		group->add(TheGameLogic->findObjectByID(unit->objectId));
		group->groupMoveToPosition(&destination, false, CMD_FROM_SCRIPT);
		return;
	}
	const PlayerIndex playerIndex = ctx.player->getPlayerIndex();
	GameMessage* select = TheMessageStream->appendMessage(GameMessage::MSG_CREATE_SELECTED_GROUP);
	select->friend_setPlayerIndex(playerIndex);
	select->appendBooleanArgument(TRUE);
	select->appendObjectIDArgument(unit->objectId);
	GameMessage* move = TheMessageStream->appendMessage(GameMessage::MSG_DO_MOVETO);
	move->friend_setPlayerIndex(playerIndex);
	move->appendLocationArgument(destination);
}

Real turnedBy(Real from, Real to)
{
	Real delta = to - from;
	while (delta > PI)
		delta -= 2.0f * PI;
	while (delta < -PI)
		delta += 2.0f * PI;
	return std::fabs(delta);
}

struct TraceStep
{
	UnsignedInt frame = 0;
	Real distance = 0.0f;
	Real turn = 0.0f;
};

class TraceRows
{
public:
	explicit TraceRows(const char* path) : m_file(path ? std::fopen(path, "a") : nullptr) {}
	~TraceRows()
	{
		if (m_file)
			std::fclose(m_file);
	}
	TraceRows(const TraceRows&) = delete;
	TraceRows& operator=(const TraceRows&) = delete;

	void text(const std::string& key, const std::string& field, const char* value)
	{
		if (m_file)
			std::fprintf(m_file, "%s\t%s\t%s\t%s\t%s\n", s_trace.sceneId.c_str(), s_trace.kind.c_str(),
				key.c_str(), field.c_str(), value);
	}

	void count(const std::string& key, const std::string& field, long value)
	{
		text(key, field, std::to_string(value).c_str());
	}

	void real(const std::string& key, const std::string& field, Real value, int digits)
	{
		char buffer[32];
		std::snprintf(buffer, sizeof(buffer), "%.*f", digits, value);
		text(key, field, buffer);
	}

private:
	FILE* m_file;
};

void reportTurnLeg(TraceRows& rows, const TraceUnit& unit, std::size_t legIndex)
{
	const TraceLeg& leg = unit.legs[legIndex];
	const UnsignedInt limit = legIndex + 1 < unit.legs.size() ? unit.legs[legIndex + 1].orderFrame : ~0u;
	std::vector<TraceStep> steps;
	const TraceSample* last = nullptr;
	const TraceSample* previous = nullptr;
	for (const TraceSample& sample : unit.samples)
	{
		if (sample.frame < leg.orderFrame)
			continue;
		if (previous)
		{
			const Real dx = sample.x - previous->x;
			const Real dy = sample.y - previous->y;
			const Real elapsed = static_cast<Real>(sample.frame - previous->frame);
			steps.push_back({sample.frame, std::sqrt(dx * dx + dy * dy) / elapsed,
				turnedBy(previous->heading, sample.heading) / elapsed});
		}
		previous = &sample;
		if (sample.frame < limit)
			last = &sample;
	}
	if (!last)
		return;

	UnsignedInt start = 0;
	UnsignedInt accel = 0;
	UnsignedInt arrive = 0;
	UnsignedInt lastFull = 0;
	UnsignedInt turnFirst = 0;
	UnsignedInt turnDone = 0;
	Real top = 0.0f;
	Real maxTurn = 0.0f;
	for (const TraceStep& step : steps)
	{
		if (!start && step.distance > TRACE_MOVING_STEP)
			start = step.frame;
		if (step.frame >= limit)
			continue;
		top = std::max(top, step.distance);
		maxTurn = std::max(maxTurn, step.turn);
	}
	for (const TraceStep& step : steps)
	{
		if (step.frame >= limit)
			continue;
		if (top > TRACE_MOVING_STEP && step.distance >= 0.95f * top)
		{
			if (!accel)
				accel = step.frame;
			lastFull = step.frame;
		}
		if (step.distance > TRACE_MOVING_STEP)
			arrive = step.frame;
		if (step.turn > TRACE_TURNING_STEP)
		{
			if (!turnFirst)
				turnFirst = step.frame;
			turnDone = step.frame;
		}
	}

	const std::string prefix = "leg" + std::to_string(legIndex + 1) + ".";
	const std::string& key = unit.templateName;
	const long order = static_cast<long>(leg.orderFrame);
	if (start)
		rows.count(key, prefix + "start_delay", static_cast<long>(start) - order);
	if (turnFirst)
	{
		rows.count(key, prefix + "turn_delay", static_cast<long>(turnFirst) - order);
		rows.count(key, prefix + "turn_frames", static_cast<long>(turnDone - turnFirst) + 1);
	}
	rows.real(key, prefix + "max_turn", maxTurn, 4);
	rows.real(key, prefix + "max_step", top, 3);
	if (accel)
		rows.count(key, prefix + "accel_frames", static_cast<long>(accel) - order);
	if (arrive)
	{
		rows.count(key, prefix + "arrive_delay", static_cast<long>(arrive) - order);
		if (accel)
			rows.count(key, prefix + "decel_frames", static_cast<long>(arrive) - static_cast<long>(lastFull));
	}
	Coord3D end = {last->x, last->y, 0.0f};
	rows.real(key, prefix + "end_error", dist2D(end, leg.target), 1);
}

void reportSpread(TraceRows& rows, const TraceUnit& unit, const std::string& field, UnsignedInt frame)
{
	const auto found = unit.spreads.find(frame);
	if (found == unit.spreads.end())
		return;
	rows.real(unit.templateName, field + "_max", found->second.maximum, 1);
	rows.real(unit.templateName, field + "_mean", found->second.mean, 1);
}

void reportFormation(TraceRows& rows, const TraceUnit& unit)
{
	rows.count(unit.templateName, "members", static_cast<long>(unit.members.size()));
	if (unit.members.size() < 3 || unit.spreads.empty())
		return;
	for (std::size_t i = 0; i < unit.legs.size(); ++i)
	{
		const UnsignedInt order = unit.legs[i].orderFrame;
		const UnsignedInt next = i + 1 < unit.legs.size() ? unit.legs[i + 1].orderFrame : order + 100;
		const std::string prefix = "leg" + std::to_string(i + 1) + ".";
		reportSpread(rows, unit, prefix + "spread_before", order - 1);
		reportSpread(rows, unit, prefix + "spread_moving", order + (next - order) / 3);

		const auto first = unit.spreads.lower_bound(order + 10);
		const auto end = unit.spreads.lower_bound(next);
		if (first == end)
			continue;
		auto stopped = end;
		--stopped;
		reportSpread(rows, unit, prefix + "spread_stopped", stopped->first);
		auto settled = end;
		while (settled != first)
		{
			auto earlier = settled;
			--earlier;
			if (std::fabs(earlier->second.maximum - stopped->second.maximum) >= SPREAD_SETTLED_BAND)
				break;
			settled = earlier;
		}
		if (settled != end)
			rows.count(unit.templateName, prefix + "settle_frames", static_cast<long>(settled->first - order));
	}
}

struct ChokeOutcome
{
	bool crossed = false;
	UnsignedInt arriveFrame = 0;
};

ChokeOutcome reportChokeUnit(TraceRows& rows, const TraceUnit& unit)
{
	ChokeOutcome outcome;
	if (unit.samples.empty() || unit.legs.empty())
		return outcome;
	const std::string key = unit.templateName + s_trace.keySuffix;
	const Coord3D target = unit.legs.front().target;
	const TraceSample* resting = &unit.samples.front();
	for (const TraceSample& sample : unit.samples)
	{
		if (sample.frame <= unit.legs.front().orderFrame)
			resting = &sample;
	}
	UnsignedInt move = 0;
	UnsignedInt cross = 0;
	for (const TraceSample& sample : unit.samples)
	{
		if (!move && sample.frame >= CHOKE_ORDER_FRAME &&
			std::fabs(sample.x - resting->x) + std::fabs(sample.y - resting->y) > 1.0f)
			move = sample.frame;
		if (!cross && sample.y > s_trace.wallY)
			cross = sample.frame;
		const Coord3D here = {sample.x, sample.y, 0.0f};
		if (!outcome.arriveFrame && dist2D(here, target) <= CHOKE_ARRIVE_RADIUS)
			outcome.arriveFrame = sample.frame;
	}
	outcome.crossed = cross != 0;
	const TraceSample& last = unit.samples.back();
	if (move)
		rows.count(key, "first_move_frame", move);
	if (cross)
		rows.count(key, "cross_wall_frame", cross);
	if (outcome.arriveFrame)
		rows.count(key, "arrive_frame", outcome.arriveFrame);
	rows.real(key, "end_x", last.x, 2);
	rows.real(key, "end_y", last.y, 2);
	rows.text(key, "status", outcome.arriveFrame ? "arrived" : (outcome.crossed ? "crossed" : "stuck"));
	return outcome;
}

void traceReportCommand(const RetailTestCommands::Context&)
{
	if (!s_trace.active)
		return;
	TraceRows rows(measuredRowsPath());
	long arrived = 0;
	long through = 0;
	UnsignedInt lastArrival = 0;
	for (const TraceUnit& unit : s_trace.units)
	{
		if (s_trace.kind == "turn")
		{
			for (std::size_t i = 0; i < unit.legs.size(); ++i)
				reportTurnLeg(rows, unit, i);
		}
		else if (s_trace.kind == "formation")
			reportFormation(rows, unit);
		else if (s_trace.kind == "choke")
		{
			const ChokeOutcome outcome = reportChokeUnit(rows, unit);
			if (outcome.arriveFrame)
			{
				++arrived;
				lastArrival = std::max(lastArrival, outcome.arriveFrame);
			}
			if (outcome.arriveFrame || outcome.crossed)
				++through;
		}
	}
	if (s_trace.kind == "choke")
	{
		const std::string key = "run" + s_trace.keySuffix;
		rows.count(key, "arrived", arrived);
		rows.count(key, "through", through);
		if (lastArrival)
			rows.count(key, "last_arrival_frame", lastArrival);
	}
	s_trace.active = false;
}
}

namespace RetailTestCommands
{
void runMeasuredMovementWatch(unsigned int frame)
{
	if (!TheGameLogic)
		return;
	if (s_trace.active)
		sampleTrace(frame);


	if (s_moveWatching && !s_moveSlots.empty())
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
}

void resetMeasuredMovementWatch()
{
	clearAllState();
}

void registerRetailMeasuredMovementTestCommands()
{
	registerAction("measured-move-watch", moveWatchCommand);
	registerAction("measured-move-order", moveOrderCommand);
	registerAction("measured-move-report", moveReportCommand);
	registerAction("measured-charge-watch", chargeWatchCommand);
	registerAction("measured-charge-order", chargeOrderCommand);
	registerAction("measured-charge-report", chargeReportCommand);
	registerAction("measured-swoop-watch", swoopWatchCommand);
	registerAction("measured-swoop-report", swoopReportCommand);
	registerAction("measured-trace-watch", traceWatchCommand);
	registerAction("measured-trace-unit", traceUnitCommand);
	registerAction("measured-trace-group", traceGroupCommand);
	registerAction("measured-trace-leg", traceLegCommand);
	registerAction("measured-trace-report", traceReportCommand);
}
}
