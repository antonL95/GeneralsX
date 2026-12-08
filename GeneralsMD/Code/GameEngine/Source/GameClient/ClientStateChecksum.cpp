#include "PreRTS.h"

#include "GameClient/ClientStateChecksum.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "Common/DrawModule.h"
#include "Common/ThingTemplate.h"
#include "GameClient/ClientStateHash.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailTestCommands.h"

namespace
{
struct Writer
{
	FILE* out = nullptr;
	UnsignedInt detailFrom = ~0u;
	UnsignedInt detailTo = 0;
	UnsignedInt lastFrame = 0;
	UnsignedInt sceneIndex = 0;
	bool wroteFrame = false;
	std::vector<Drawable*> drawables;

	Writer()
	{
		const char* path = std::getenv("GENERALSX_TEST_CLIENT_CRC");
		if (!path || !*path)
			return;
		out = std::fopen(path, "w");
		if (const char* detail = std::getenv("GENERALSX_TEST_CLIENT_CRC_DETAIL"))
			std::sscanf(detail, "%u-%u", &detailFrom, &detailTo);
		drawables.reserve(4096);
	}
};

Writer& writer()
{
	static Writer instance;
	return instance;
}

const char* templateName(const Drawable* draw)
{
	const ThingTemplate* tmpl = draw->getTemplate();
	return tmpl ? tmpl->getName().str() : "-";
}

void hashDrawable(Drawable* draw, ClientStateHash& one)
{
	const UnsignedInt id = static_cast<UnsignedInt>(draw->getID());
	const Object* object = draw->getObject();
	const UnsignedInt objectId = object ? static_cast<UnsignedInt>(object->getID()) : 0u;
	one.put(ClientStateHash::Ids, id);
	one.put(ClientStateHash::Ids, objectId);
	one.putString(ClientStateHash::Ids, templateName(draw));

	const ModelConditionFlags& flags = draw->getModelConditionFlags();
	for (Int bit = 0; bit < MODELCONDITION_COUNT; ++bit)
	{
		if (flags.test(static_cast<ModelConditionFlagType>(bit)))
			one.put(ClientStateHash::Conditions, bit);
	}

	const UnsignedInt weaponTiming = draw->getWeaponTimingDuration();
	one.put(ClientStateHash::Animation, weaponTiming);

	if (const Matrix3D* transform = draw->getTransformMatrix())
	{
		for (Int row = 0; row < 3; ++row)
		{
			for (Int col = 0; col < 4; ++col)
			{
				const Real v = (*transform)[row][col];
				one.put(ClientStateHash::Transform, v);
			}
		}
	}
	const Real scale = draw->getInstanceScale();
	one.put(ClientStateHash::Transform, scale);

	const Bool hidden = draw->isDrawableEffectivelyHidden();
	const Bool selectable = draw->isSelectable();
	const Real opacity = draw->getEffectiveOpacity();
	const Real secondPass = draw->getSecondMaterialPassOpacity();
	const Int stealth = static_cast<Int>(draw->getStealthLook());
	const Color indicator = draw->getIndicatorColor();
	one.put(ClientStateHash::Visibility, hidden);
	one.put(ClientStateHash::Visibility, selectable);
	one.put(ClientStateHash::Visibility, opacity);
	one.put(ClientStateHash::Visibility, secondPass);
	one.put(ClientStateHash::Visibility, stealth);
	one.put(ClientStateHash::Visibility, indicator);

	const Bool shadows = draw->getShadowsEnabled();
	one.put(ClientStateHash::Shadow, shadows);

	const Int decal = static_cast<Int>(draw->getTerrainDecalType());
	one.put(ClientStateHash::Effects, decal);

	for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
		(*dm)->hashClientState(one);
}

void printFields(FILE* out, const ClientStateHash& h)
{
	for (int f = 0; f < ClientStateHash::Count; ++f)
		std::fprintf(out, " %s=%08X", ClientStateHash::fieldName(static_cast<ClientStateHash::Field>(f)), h.value[f]);
	std::fputc('\n', out);
}
}

namespace ClientStateChecksum
{
bool enabled()
{
	return writer().out != nullptr;
}

void write(Drawable* first, std::size_t deferredDestroys)
{
	Writer& w = writer();
	if (!w.out || !TheGameLogic)
		return;
	const GameMode mode = TheGameLogic->getGameMode();
	if (mode == GAME_SHELL || mode == GAME_NONE)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (w.wroteFrame && frame == w.lastFrame)
		return;
	if (!w.wroteFrame || frame < w.lastFrame)
	{
		std::fprintf(w.out, "S %u %s\n", w.sceneIndex, RetailTestCommands::currentSceneId());
		++w.sceneIndex;
	}
	w.wroteFrame = true;
	w.lastFrame = frame;

	w.drawables.clear();
	for (Drawable* draw = first; draw; draw = draw->getNextDrawable())
		w.drawables.push_back(draw);
	std::sort(w.drawables.begin(), w.drawables.end(), [](const Drawable* a, const Drawable* b)
	{
		return a->getID() < b->getID();
	});

	const bool detail = frame >= w.detailFrom && frame <= w.detailTo;
	ClientStateHash total;
	for (Drawable* draw : w.drawables)
	{
		ClientStateHash one;
		hashDrawable(draw, one);
		total.merge(one);
		if (detail)
		{
			const Object* object = draw->getObject();
			std::fprintf(w.out, "D %u %u %u %s", frame, static_cast<UnsignedInt>(draw->getID()),
				object ? static_cast<UnsignedInt>(object->getID()) : 0u, templateName(draw));
			printFields(w.out, one);
		}
	}
	const Bool pendingEvents = TheGameLogic->hasPendingClientEvents();
	const UnsignedInt destroys = static_cast<UnsignedInt>(deferredDestroys);
	total.put(ClientStateHash::Pending, pendingEvents);
	total.put(ClientStateHash::Pending, destroys);

	std::fprintf(w.out, "%u %08X n=%u", frame, total.total(), static_cast<UnsignedInt>(w.drawables.size()));
	printFields(w.out, total);
	std::fflush(w.out);
}
}
