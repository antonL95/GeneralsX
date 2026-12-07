#pragma once

#include <string_view>

#include "Lib/BaseType.h"
#include "Common/GameType.h"

class Object;
struct Coord3D;

namespace FeatureFence
{
enum class FenceEvent
{
	Damage,
	Aura,
	Collision,
	Path,
	Money,
	Upgrade,
	Science,
	Hero,
	Experience,
};

bool enabled();
void registerCase(std::string_view id, Int playerIndex, const Coord3D& position, Real radius);
void finishCase(std::string_view id);
void observeObject(const Object& object);
void note(FenceEvent kind, ObjectID from, ObjectID to, const Coord3D* where);
void notePlayer(FenceEvent kind, Int playerIndex, ObjectID by = INVALID_ID);
void resetForScene();

class ScopedActor
{
public:
	explicit ScopedActor(ObjectID actor);
	~ScopedActor();
	ScopedActor(const ScopedActor&) = delete;
	ScopedActor& operator=(const ScopedActor&) = delete;

private:
	ObjectID m_previous = INVALID_ID;
	bool m_active = false;
};
}
