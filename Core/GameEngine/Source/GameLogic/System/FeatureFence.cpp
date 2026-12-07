#include "PreRTS.h"

#include "GameLogic/FeatureFence.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <map>
#include <set>
#include <string>
#include <tuple>
#include <vector>

#include "Common/Player.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "Lib/Coord3D.h"

namespace FeatureFence
{
namespace
{
constexpr size_t noCase = std::numeric_limits<size_t>::max();

struct Case
{
	std::string id;
	Int playerIndex;
	Coord3D center;
	Real radius;
	ObjectID firstObject;
	UnsignedInt endFrame = std::numeric_limits<UnsignedInt>::max();
};

struct FenceState
{
	std::vector<Case> cases;
	std::map<ObjectID, size_t> objects;
	std::set<std::tuple<FenceEvent, size_t, size_t>> reported;
	UnsignedInt frame = 0;
	ObjectID actor = INVALID_ID;
};

const std::string rowsPath = [] {
	const char* value = std::getenv("GENERALSX_FEATURE_ROWS");
	return value ? std::string(value) : std::string();
}();

FenceState s_fence;

FenceState& state()
{
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (frame < s_fence.frame)
		s_fence = FenceState{};
	if (frame != s_fence.frame)
		s_fence.reported.clear();
	s_fence.frame = frame;
	return s_fence;
}

const char* eventName(FenceEvent kind)
{
	switch (kind)
	{
		case FenceEvent::Damage: return "damage";
		case FenceEvent::Aura: return "aura";
		case FenceEvent::Collision: return "collision";
		case FenceEvent::Path: return "path";
		case FenceEvent::Money: return "money";
		case FenceEvent::Upgrade: return "upgrade";
		case FenceEvent::Science: return "science";
		case FenceEvent::Hero: return "hero";
		case FenceEvent::Experience: return "experience";
	}
	return "";
}

double distanceSquared(const Coord3D& first, const Coord3D& second)
{
	const double dx = static_cast<double>(first.x) - second.x;
	const double dy = static_cast<double>(first.y) - second.y;
	return dx * dx + dy * dy;
}

bool intersects(const Case& region, const Coord3D& start, const Coord3D& end)
{
	const double dx = static_cast<double>(end.x) - start.x;
	const double dy = static_cast<double>(end.y) - start.y;
	const double lengthSquared = dx * dx + dy * dy;
	const double px = static_cast<double>(region.center.x) - start.x;
	const double py = static_cast<double>(region.center.y) - start.y;
	const double along = lengthSquared > 0.0 ? std::clamp((px * dx + py * dy) / lengthSquared, 0.0, 1.0) : 0.0;
	const double x = px - along * dx;
	const double y = py - along * dy;
	return x * x + y * y <= static_cast<double>(region.radius) * region.radius;
}

size_t caseOf(FenceState& fence, const Object* object)
{
	if (!object || object->getID() == INVALID_ID)
		return noCase;
	const auto it = fence.objects.find(object->getID());
	if (it != fence.objects.end())
		return it->second;

	const Object* container = object->getContainedBy();
	for (ObjectID related : {object->getProducerID(), container ? container->getID() : INVALID_ID})
	{
		const auto owner = fence.objects.find(related);
		if (owner != fence.objects.end())
			return fence.objects.emplace(object->getID(), owner->second).first->second;
	}

	const Player* player = object->getControllingPlayer();
	double closest = std::numeric_limits<double>::infinity();
	size_t cell = noCase;
	bool matchingPlayer = false;
	for (size_t i = 0; i < fence.cases.size(); ++i)
	{
		const Case& candidate = fence.cases[i];
		if (candidate.endFrame < fence.frame || object->getID() < candidate.firstObject)
			continue;
		const double distance = distanceSquared(candidate.center, *object->getPosition());
		if (distance > static_cast<double>(candidate.radius) * candidate.radius)
			continue;
		const bool samePlayer = player && candidate.playerIndex == player->getPlayerIndex();
		if ((samePlayer && !matchingPlayer) || (samePlayer == matchingPlayer && distance < closest))
		{
			closest = distance;
			cell = i;
			matchingPlayer = samePlayer;
		}
	}
	if (cell != noCase)
		fence.objects.emplace(object->getID(), cell);
	return cell;
}

size_t caseOf(FenceState& fence, ObjectID id)
{
	const auto owned = fence.objects.find(id);
	return owned == fence.objects.end() ? caseOf(fence, TheGameLogic->findObjectByID(id)) : owned->second;
}

void report(FenceState& fence, FenceEvent kind, size_t from, size_t to)
{
	if (!fence.reported.emplace(kind, from, to).second)
		return;
	if (FILE* output = std::fopen(rowsPath.c_str(), "a"))
	{
		std::fprintf(output, "FENCE %s %s %s %u\n", fence.cases[from].id.c_str(), fence.cases[to].id.c_str(),
			eventName(kind), static_cast<unsigned>(fence.frame));
		std::fclose(output);
	}
}
}

bool enabled()
{
	return !rowsPath.empty();
}

void registerCase(std::string_view id, Int playerIndex, const Coord3D& position, Real radius)
{
	if (!enabled() || !TheGameLogic)
		return;
	FenceState& fence = state();
	const auto found = std::find_if(fence.cases.begin(), fence.cases.end(), [id](const Case& entry) { return entry.id == id; });
	if (found == fence.cases.end())
		fence.cases.push_back({std::string(id), playerIndex, position, radius, TheGameLogic->getObjectIDCounter()});
}

void finishCase(std::string_view id)
{
	if (!enabled() || !TheGameLogic)
		return;
	FenceState& fence = state();
	const auto found = std::find_if(fence.cases.begin(), fence.cases.end(), [id](const Case& entry) { return entry.id == id; });
	if (found != fence.cases.end())
		found->endFrame = fence.frame;
}

void observeObject(const Object& object)
{
	if (enabled() && TheGameLogic)
		caseOf(state(), &object);
}

void note(FenceEvent kind, ObjectID from, ObjectID to, const Coord3D* where)
{
	if (!enabled() || !TheGameLogic)
		return;
	FenceState& fence = state();
	const size_t sourceCase = caseOf(fence, from);
	if (sourceCase == noCase)
		return;

	const size_t targetCase = caseOf(fence, to);
	if (targetCase != noCase && targetCase != sourceCase)
		report(fence, kind, sourceCase, targetCase);
	if (kind == FenceEvent::Path && where)
	{
		const Object* source = TheGameLogic->findObjectByID(from);
		if (!source)
			return;
		for (size_t i = 0; i < fence.cases.size(); ++i)
			if (i != sourceCase && intersects(fence.cases[i], *source->getPosition(), *where))
				report(fence, kind, sourceCase, i);
	}
}

void notePlayer(FenceEvent kind, Int playerIndex, ObjectID by)
{
	if (!enabled() || !TheGameLogic)
		return;
	FenceState& fence = state();
	if (by == INVALID_ID)
		by = fence.actor;
	if (by == INVALID_ID)
		return;
	const size_t source = caseOf(fence, by);
	if (source != noCase && fence.cases[source].playerIndex == playerIndex && fence.cases[source].endFrame >= fence.frame)
		return;

	bool reported = false;
	for (size_t i = 0; i < fence.cases.size(); ++i)
	{
		const Case& candidate = fence.cases[i];
		if (candidate.playerIndex == playerIndex && candidate.endFrame >= fence.frame)
		{
			report(fence, kind, source == noCase ? i : source, i);
			reported = true;
		}
	}
	if (!reported && source != noCase)
		report(fence, kind, source, source);
}

ScopedActor::ScopedActor(ObjectID actor)
{
	if (enabled() && TheGameLogic && actor != INVALID_ID)
	{
		FenceState& fence = state();
		m_previous = fence.actor;
		fence.actor = actor;
		m_active = true;
	}
}

ScopedActor::~ScopedActor()
{
	if (m_active)
		state().actor = m_previous;
}

void resetForScene()
{
	s_fence = FenceState{};
}
}
