#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "Common/AttributeModifierRules.h"
#include "Common/MessageStream.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Object.h"

namespace RetailTestCommands
{
void runMeasuredStructureWatch(unsigned int frame);
}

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

struct ModifierState
{
	std::set<std::string> all;
	std::set<std::string> armor;
	std::set<std::string> stance;
	std::set<std::string> formation;

	Bool aggressive() const
	{
		return std::any_of(stance.begin(), stance.end(),
			[](const std::string& name) { return name.find("Aggressive") != std::string::npos; });
	}

	const char* label() const
	{
		if (aggressive())
			return formation.empty() ? "aggressive" : "both";
		return formation.empty() ? "none" : "block";
	}
};

struct Tracked
{
	ObjectID id = INVALID_ID;
	std::string templateName;
	std::string lane;
	Real experience = 0.0f;
	Bool dead = FALSE;
	ModifierState modifiers;
};

struct Hit
{
	UnsignedInt frame = 0;
	ObjectID attackerId = INVALID_ID;
	ObjectID victimId = INVALID_ID;
	std::string attacker;
	std::string attackerLane;
	std::string victim;
	std::string victimLane;
	Int damageType = 0;
	std::string damageName;
	Real amount = 0.0f;
	Real dealt = 0.0f;
	Real healthBefore = 0.0f;
	Real healthAfter = 0.0f;
	std::optional<Real> attackerSpeed;
	std::optional<Real> distance;
	std::string bearingBin;
	std::string facingBin;
	ModifierState victimModifiers;
	std::string attackerState;
};

struct Shot
{
	UnsignedInt frame = 0;
	ObjectID shooterId = INVALID_ID;
	std::string shooter;
	std::string shooterLane;
	ObjectID victimId = INVALID_ID;
	std::string victimLane;
	Coord3D shooterPosition = {0.0f, 0.0f, 0.0f};
	Coord3D victimPosition = {0.0f, 0.0f, 0.0f};
	bool hasVictim = false;
};

struct PositionSample
{
	UnsignedInt frame = 0;
	ObjectID id = INVALID_ID;
	std::string lane;
	Coord3D position = {0.0f, 0.0f, 0.0f};
};

struct StateSample
{
	UnsignedInt frame = 0;
	std::string lane;
	ModifierState modifiers;
};

struct Death
{
	UnsignedInt frame = 0;
	ObjectID id = INVALID_ID;
	std::string templateName;
	std::string lane;
};

struct ExperienceEvent
{
	UnsignedInt frame = 0;
	ObjectID id = INVALID_ID;
	std::string templateName;
	std::string lane;
	std::string role;
	Real before = 0.0f;
	Real after = 0.0f;
};

struct HitWatch
{
	bool watching = false;
	std::string sceneId;
	std::vector<Tracked> tracked;
	std::map<ObjectID, std::size_t> indexById;
	std::map<ObjectID, Real> speeds;
	std::vector<Hit> hits;
	std::vector<Shot> shots;
	std::vector<PositionSample> positions;
	UnsignedInt positionFrames = 0;
	std::vector<std::pair<std::string, ObjectID>> hitLanes;
	std::vector<StateSample> states;
	std::vector<Death> deaths;
	std::vector<ExperienceEvent> experienceStarts;
	std::vector<ExperienceEvent> experienceChanges;
};

HitWatch& s_hitWatch = *new HitWatch;

const Object* namedContainer(const Object* obj)
{
	constexpr Int MAX_CONTAINER_DEPTH = 4;
	for (Int depth = 0; obj && depth <= MAX_CONTAINER_DEPTH; ++depth, obj = obj->getContainedBy())
		if (obj->getName().isNotEmpty())
			return obj;
	return nullptr;
}

const Object* namedHolder(const Object* obj)
{
	if (const Object* container = namedContainer(obj))
		return container;
	if (obj->isKindOf(KINDOF_PROJECTILE))
		return nullptr;
	return namedContainer(TheGameLogic->findObjectByID(obj->getProducerID()));
}

std::string laneOf(const Object* obj)
{
	const Object* holder = namedHolder(obj);
	return holder ? holder->getName().str() : "";
}

void addModifiers(const Object* obj, ModifierState& state)
{
	const AttributeModifierHelper* helper = obj ? obj->getAttributeModifierHelper() : nullptr;
	if (!helper || !TheAttributeModifierStore)
		return;
	for (const AttributeModifierRules::Active& active : helper->getStack().active())
	{
		const ModifierListTemplate* list = TheAttributeModifierStore->get(active.list);
		if (!list)
			continue;
		const std::string name = list->m_name.str();
		const AttributeModifierRules::ListDef& def = TheAttributeModifierStore->def(active.list);
		state.all.insert(name);
		if (name.find("Stance") != std::string::npos)
			state.stance.insert(name);
		if (def.category == AttributeModifierRules::FORMATION)
			state.formation.insert(name);
		if (std::any_of(def.entries.begin(), def.entries.end(),
			[](const AttributeModifierRules::Entry& entry) { return entry.kind == AttributeModifierRules::ARMOR; }))
			state.armor.insert(name);
	}
}

ModifierState modifiersOf(Object* obj)
{
	ModifierState state;
	addModifiers(obj, state);
	addModifiers(HordeContain::getAnchor(obj), state);
	return state;
}

Real planarSpeed(const Object* obj)
{
	const PhysicsBehavior* physics = obj->getPhysics();
	if (!physics)
		return 0.0f;
	const Coord3D* velocity = physics->getVelocity();
	return std::sqrt(velocity->x * velocity->x + velocity->y * velocity->y);
}

Real experienceOf(const Object* obj)
{
	return obj->getExperienceTracker() ? obj->getExperienceTracker()->getRetailExperience() : 0.0f;
}

std::string experienceRole(Object* obj)
{
	return HordeContain::getAnchor(obj) ? "member" : "anchor";
}

std::string angleBin(Real radians)
{
	constexpr Int STEP = 30;
	double degrees = std::fmod(radians * 180.0 / 3.14159265358979323846, 360.0);
	if (degrees < 0.0)
		degrees += 360.0;
	return std::to_string((static_cast<Int>(degrees / STEP) % (360 / STEP)) * STEP);
}

const Tracked* findTracked(ObjectID id)
{
	const auto found = s_hitWatch.indexById.find(id);
	return found == s_hitWatch.indexById.end() ? nullptr : &s_hitWatch.tracked[found->second];
}

const Tracked* track(Object* obj, UnsignedInt frame)
{
	const auto found = s_hitWatch.indexById.find(obj->getID());
	if (found != s_hitWatch.indexById.end())
	{
		Tracked& known = s_hitWatch.tracked[found->second];
		if (known.lane == "-")
		{
			const std::string name = laneOf(obj);
			if (!name.empty())
				known.lane = name;
		}
		return &known;
	}
	if (!obj->getTemplate() || !obj->getBodyModule())
		return nullptr;
	const std::string name = laneOf(obj);
	const std::string lane = name.empty() ? "-" : name;
	Tracked tracked;
	tracked.id = obj->getID();
	tracked.templateName = obj->getTemplate()->getName().str();
	tracked.lane = lane;
	tracked.experience = experienceOf(obj);
	tracked.modifiers = modifiersOf(obj);
	s_hitWatch.experienceStarts.push_back({frame, tracked.id, tracked.templateName, lane, experienceRole(obj),
		tracked.experience, tracked.experience});
	s_hitWatch.indexById.emplace(tracked.id, s_hitWatch.tracked.size());
	s_hitWatch.tracked.push_back(std::move(tracked));
	return &s_hitWatch.tracked.back();
}

void discoverObjects(UnsignedInt frame)
{
	for (Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (obj->getPhysics())
			s_hitWatch.speeds[obj->getID()] = planarSpeed(obj);
		const Tracked* known = findTracked(obj->getID());
		if ((!known || known->lane == "-") && !laneOf(obj).empty())
			track(obj, frame);
	}
}

Bool hasLane(Object* obj, ObjectID id)
{
	const Tracked* known = findTracked(id);
	return (known && known->lane != "-") || (obj && !laneOf(obj).empty());
}

void recordHit(const Tracked& victim, Object* target, const DamageInfo& info, Real healthBefore)
{
	Hit hit;
	hit.frame = TheGameLogic->getFrame();
	hit.attackerId = info.in.m_sourceID;
	hit.victimId = victim.id;
	hit.victim = victim.templateName;
	hit.victimLane = victim.lane;
	hit.damageType = static_cast<Int>(info.in.m_damageType);
	const char* name = DamageTypeFlags::getNameFromSingleBit(info.in.m_damageType);
	hit.damageName = name ? name : "-";
	hit.amount = info.in.m_amount;
	hit.dealt = info.out.m_actualDamageDealt;
	hit.healthBefore = healthBefore;
	hit.healthAfter = target->getBodyModule()->getHealth();
	hit.victimModifiers = victim.modifiers;
	hit.attacker = "-";
	hit.attackerLane = "-";
	hit.attackerState = "-";
	hit.bearingBin = "-";
	hit.facingBin = "-";
	if (const Tracked* attacker = findTracked(hit.attackerId))
	{
		hit.attacker = attacker->templateName;
		hit.attackerLane = attacker->lane;
		hit.attackerState = attacker->modifiers.label();
	}
	else if (const Object* source = TheGameLogic->findObjectByID(hit.attackerId))
	{
		hit.attacker = source->getTemplate()->getName().str();
	}
	const auto speed = s_hitWatch.speeds.find(hit.attackerId);
	if (speed != s_hitWatch.speeds.end())
		hit.attackerSpeed = speed->second;
	const Object* source = TheGameLogic->findObjectByID(hit.attackerId);
	if (source && source->getPosition() && target->getPosition())
	{
		const Real bearing = std::atan2(source->getPosition()->y - target->getPosition()->y,
			source->getPosition()->x - target->getPosition()->x);
		hit.distance = dist2D(*source->getPosition(), *target->getPosition());
		hit.bearingBin = angleBin(bearing);
		hit.facingBin = angleBin(bearing - target->getOrientation());
	}
	const Object* holder = namedHolder(target);
	const std::pair<std::string, ObjectID> lane{victim.lane, holder ? holder->getID() : victim.id};
	if (victim.lane != "-" && std::find(s_hitWatch.hitLanes.begin(), s_hitWatch.hitLanes.end(), lane) == s_hitWatch.hitLanes.end())
		s_hitWatch.hitLanes.push_back(lane);
	s_hitWatch.hits.push_back(std::move(hit));
}

void observeDamage(Object* target, const DamageInfo& info, Real healthBefore)
{
	const ObjectID sourceId = info.in.m_sourceID;
	Object* source = TheGameLogic->findObjectByID(sourceId);
	if (!hasLane(target, target->getID()) && !hasLane(source, sourceId))
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (source)
		track(source, frame);
	if (const Tracked* victim = track(target, frame))
		recordHit(*victim, target, info, healthBefore);
}

void observeShot(const Object* shooterObject, const Object* victimObject)
{
	if (!shooterObject || !shooterObject->getPosition())
		return;
	const ObjectID shooterId = shooterObject->getID();
	const ObjectID victimId = victimObject ? victimObject->getID() : INVALID_ID;
	Object* shooter = TheGameLogic->findObjectByID(shooterId);
	Object* victim = TheGameLogic->findObjectByID(victimId);
	if (!shooter || (!hasLane(shooter, shooterId) && !hasLane(victim, victimId)))
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const Tracked* shooterTrack = track(shooter, frame);
	const Tracked* victimTrack = victim ? track(victim, frame) : nullptr;
	Shot shot;
	shot.frame = frame;
	shot.shooterId = shooterId;
	shot.shooter = shooter->getTemplate()->getName().str();
	shot.shooterLane = shooterTrack ? shooterTrack->lane : "-";
	shot.shooterPosition = *shooter->getPosition();
	shot.victimId = victimId;
	shot.victimLane = victimTrack ? victimTrack->lane : "-";
	if (victim && victim->getPosition())
	{
		shot.hasVictim = true;
		shot.victimPosition = *victim->getPosition();
	}
	s_hitWatch.shots.push_back(std::move(shot));
}

void samplePositions(UnsignedInt frame)
{
	if (frame > s_hitWatch.positionFrames)
		return;
	for (const Tracked& tracked : s_hitWatch.tracked)
	{
		if (tracked.lane == "-" || tracked.dead)
			continue;
		const Object* obj = TheGameLogic->findObjectByID(tracked.id);
		if (obj && obj->getPosition())
			s_hitWatch.positions.push_back({frame, tracked.id, tracked.lane, *obj->getPosition()});
	}
}

void observeDeaths(UnsignedInt frame)
{
	for (Tracked& tracked : s_hitWatch.tracked)
	{
		if (tracked.dead)
			continue;
		const Object* obj = TheGameLogic->findObjectByID(tracked.id);
		if (!obj || !obj->getBodyModule() || obj->isEffectivelyDead())
		{
			tracked.dead = TRUE;
			s_hitWatch.deaths.push_back({frame, tracked.id, tracked.templateName, tracked.lane});
		}
	}
}

void sampleTracked(UnsignedInt frame)
{
	for (Tracked& tracked : s_hitWatch.tracked)
	{
		Object* obj = TheGameLogic->findObjectByID(tracked.id);
		if (!obj || !obj->getBodyModule())
			continue;
		const Real experience = experienceOf(obj);
		if (experience != tracked.experience)
			s_hitWatch.experienceChanges.push_back({frame, tracked.id, tracked.templateName, tracked.lane,
				experienceRole(obj), tracked.experience, experience});
		tracked.experience = experience;
		tracked.modifiers = modifiersOf(obj);
	}
}

void sampleHitLanes(UnsignedInt frame)
{
	for (const auto& [lane, anchorId] : s_hitWatch.hitLanes)
	{
		const Object* anchor = TheGameLogic->findObjectByID(anchorId);
		if (!anchor || anchor->isEffectivelyDead())
			continue;
		StateSample sample{frame, lane, {}};
		addModifiers(anchor, sample.modifiers);
		const ContainModuleInterface* contain = HordeContain::get(anchor) ? anchor->getContain() : nullptr;
		if (const ContainedItemsList* members = contain ? contain->getContainedItemsList() : nullptr)
		{
			for (const Object* member : *members)
				if (!member->isEffectivelyDead())
					addModifiers(member, sample.modifiers);
		}
		s_hitWatch.states.push_back(std::move(sample));
	}
}

void runHitWatch(UnsignedInt frame)
{
	if (!s_hitWatch.watching)
		return;
	observeDeaths(frame);
	discoverObjects(frame);
	sampleTracked(frame);
	sampleHitLanes(frame);
	samplePositions(frame);
}

void endHitWatch()
{
	RetailTestCommands::damageObserver = nullptr;
	RetailTestCommands::shotObserver = nullptr;
	s_hitWatch = HitWatch();
}

void hitWatchCommand(const RetailTestCommands::Context& ctx)
{
	endHitWatch();
	s_hitWatch.watching = true;
	s_hitWatch.sceneId = (ctx.argument && *ctx.argument) ? ctx.argument : "scene";
	RetailTestCommands::damageObserver = observeDamage;
	RetailTestCommands::shotObserver = observeShot;
	const std::shared_ptr<void> endOnGameReset(nullptr, [](void*) { endHitWatch(); });
	RetailTestCommands::watchClientFrames([endOnGameReset] { return true; });
}

std::string joined(const std::set<std::string>& names)
{
	std::string out;
	for (const std::string& name : names)
	{
		if (!out.empty())
			out += '+';
		out += name;
	}
	return out.empty() ? "-" : out;
}

std::string numbered(std::size_t index)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%06zu", index + 1);
	return text;
}

struct RowWriter
{
	FILE* out;
	const char* sceneId;
	const char* kind;
	std::string key;

	void operator()(const char* field, const std::string& value) const
	{
		std::fprintf(out, "%s\t%s\t%s\t%s\t%s\n", sceneId, kind, key.c_str(), field, value.c_str());
	}

	void operator()(const char* field, Real value) const
	{
		char text[32];
		std::snprintf(text, sizeof(text), "%.6g", value);
		(*this)(field, std::string(text));
	}

	void operator()(const char* field, const std::optional<Real>& value) const
	{
		if (value)
			(*this)(field, *value);
		else
			(*this)(field, std::string("-"));
	}

	void count(const char* field, UnsignedInt value) const
	{
		(*this)(field, std::to_string(value));
	}
};

void writeState(const RowWriter& row, const ModifierState& state)
{
	row("aggressive", std::string(state.aggressive() ? "yes" : "no"));
	row("formation_on", std::string(state.formation.empty() ? "no" : "yes"));
	row("stance", joined(state.stance));
	row("formation", joined(state.formation));
	row("state", std::string(state.label()));
}

void writeHits(FILE* out, const char* sid)
{
	for (std::size_t i = 0; i < s_hitWatch.hits.size(); ++i)
	{
		const Hit& hit = s_hitWatch.hits[i];
		const RowWriter row{out, sid, "hit", numbered(i)};
		row.count("frame", hit.frame);
		row("attacker_lane", hit.attackerLane);
		row("attacker_template", hit.attacker);
		row.count("attacker_id", hit.attackerId);
		row("victim_lane", hit.victimLane);
		row("victim_template", hit.victim);
		row.count("victim_id", hit.victimId);
		row.count("damage_type", static_cast<UnsignedInt>(hit.damageType));
		row("damage_name", hit.damageName);
		row("amount", hit.amount);
		row("dealt", hit.dealt);
		row("health_before", hit.healthBefore);
		row("health_after", hit.healthAfter);
		writeState(row, hit.victimModifiers);
		row("victim_modifiers", joined(hit.victimModifiers.armor));
		row("victim_all_modifiers", joined(hit.victimModifiers.all));
		row("attacker_state", hit.attackerState);
		row("bearing_bin", hit.bearingBin);
		row("facing_bin", hit.facingBin);
		row("distance", hit.distance);
	}
}

void writeContacts(FILE* out, const char* sid)
{
	std::size_t index = 0;
	for (const Hit& hit : s_hitWatch.hits)
	{
		if (hit.damageType != DAMAGE_CRUSH)
			continue;
		std::optional<Real> revenge;
		if (hit.attackerId != INVALID_ID)
		{
			revenge = 0.0f;
			for (const Hit& other : s_hitWatch.hits)
				if (other.frame == hit.frame && other.attackerId == hit.victimId && other.victimId == hit.attackerId)
					*revenge += other.dealt;
		}
		const RowWriter row{out, sid, "contact", numbered(index++)};
		row.count("frame", hit.frame);
		row("crusher_lane", hit.attackerLane);
		row("crusher_template", hit.attacker);
		row.count("crusher_id", hit.attackerId);
		row("victim_lane", hit.victimLane);
		row("victim_template", hit.victim);
		row.count("victim_id", hit.victimId);
		row("speed", hit.attackerSpeed);
		row("amount", hit.amount);
		row("dealt", hit.dealt);
		row("health_before", hit.healthBefore);
		row("health_after", hit.healthAfter);
		row("revenge", revenge);
		writeState(row, hit.victimModifiers);
	}
}

void writeExperience(FILE* out, const char* sid, const char* kind, const std::vector<ExperienceEvent>& events, bool changes)
{
	for (std::size_t i = 0; i < events.size(); ++i)
	{
		const ExperienceEvent& event = events[i];
		const RowWriter row{out, sid, kind, numbered(i)};
		row.count("frame", event.frame);
		row("lane", event.lane);
		row("template", event.templateName);
		row.count("object_id", event.id);
		row("role", event.role);
		if (changes)
		{
			row("xp_before", event.before);
			row("xp_after", event.after);
		}
		else
			row("xp", event.before);
	}
}

void writeShots(FILE* out, const char* sid)
{
	for (std::size_t i = 0; i < s_hitWatch.shots.size(); ++i)
	{
		const Shot& shot = s_hitWatch.shots[i];
		const RowWriter row{out, sid, "shot", numbered(i)};
		row.count("frame", shot.frame);
		row.count("shooter_id", shot.shooterId);
		row("shooter_template", shot.shooter);
		row("shooter_lane", shot.shooterLane);
		row("victim_lane", shot.victimLane);
		row("shooter_x", shot.shooterPosition.x);
		row("shooter_y", shot.shooterPosition.y);
		if (shot.hasVictim)
		{
			row("victim_x", shot.victimPosition.x);
			row("victim_y", shot.victimPosition.y);
		}
	}
}

void writePositions(FILE* out, const char* sid)
{
	for (std::size_t i = 0; i < s_hitWatch.positions.size(); ++i)
	{
		const PositionSample& sample = s_hitWatch.positions[i];
		const RowWriter row{out, sid, "pos", numbered(i)};
		row.count("frame", sample.frame);
		row.count("object_id", sample.id);
		row("lane", sample.lane);
		row("x", sample.position.x);
		row("y", sample.position.y);
	}
}

void trackPositionsCommand(const RetailTestCommands::Context& ctx)
{
	s_hitWatch.positionFrames = static_cast<UnsignedInt>(std::max(0, ctx.ordinal));
}

void hitReportCommand(const RetailTestCommands::Context& ctx)
{
	const char* path = measuredRowsPath();
	const std::string sid = (ctx.argument && *ctx.argument) ? std::string(ctx.argument) : s_hitWatch.sceneId;
	if (FILE* out = path ? std::fopen(path, "a") : nullptr)
	{
		writeHits(out, sid.c_str());
		writeShots(out, sid.c_str());
		writePositions(out, sid.c_str());
		writeContacts(out, sid.c_str());
		for (const StateSample& sample : s_hitWatch.states)
		{
			const RowWriter row{out, sid.c_str(), "state", sample.lane + ":" + std::to_string(sample.frame)};
			writeState(row, sample.modifiers);
		}
		for (std::size_t i = 0; i < s_hitWatch.deaths.size(); ++i)
		{
			const Death& death = s_hitWatch.deaths[i];
			const RowWriter row{out, sid.c_str(), "death", numbered(i)};
			row.count("frame", death.frame);
			row("lane", death.lane);
			row("template", death.templateName);
			row.count("object_id", death.id);
		}
		writeExperience(out, sid.c_str(), "xp-start", s_hitWatch.experienceStarts, false);
		writeExperience(out, sid.c_str(), "xp-sample", s_hitWatch.experienceChanges, true);
		const RowWriter total{out, sid.c_str(), "hit-total", "all"};
		total.count("hits", static_cast<UnsignedInt>(s_hitWatch.hits.size()));
		std::fclose(out);
	}
	std::fprintf(stderr, "TEST measured-hit %s hits=%zu\n", sid.c_str(), s_hitWatch.hits.size());
	std::fflush(stderr);
	endHitWatch();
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
	endHitWatch();
}

void runMeasuredDamageWatch(unsigned int frame)
{
	if (!TheGameLogic)
		return;
	runHitWatch(frame);
	runMeasuredStructureWatch(frame);
	if (!s_watching)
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
	registerAction("measured-hit-watch", hitWatchCommand);
	registerAction("measured-hit-report", hitReportCommand);
	registerAction("measured-track-positions", trackPositionsCommand);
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
