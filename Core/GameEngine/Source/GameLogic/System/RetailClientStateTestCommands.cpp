#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

#include "Common/ModelState.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

namespace
{
std::string formatModelConditions(const ModelConditionFlags& flags)
{
	std::string out;
	for (Int bit = 0; bit < MODELCONDITION_COUNT; ++bit)
	{
		if (!flags.test(static_cast<ModelConditionFlagType>(bit)))
			continue;
		if (!out.empty())
			out.push_back(',');
		out += std::to_string(bit);
	}
	return out.empty() ? "-" : out;
}

void dumpClientState(const RetailTestCommands::Context& ctx)
{
	const UnsignedInt frame = ctx.frame;
	RetailTestCommands::deferAfterDrain([frame]()
	{
		if (!TheGameLogic)
			return;
		std::vector<const Object*> objects;
		for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
			objects.push_back(obj);
		std::sort(objects.begin(), objects.end(), [](const Object* a, const Object* b)
		{
			return a->getID() < b->getID();
		});
		for (const Object* obj : objects)
		{
			const Drawable* drawable = obj->getDrawable();
			if (!drawable)
				continue;
			const std::string cond = formatModelConditions(drawable->getModelConditionFlags());
			std::fprintf(stderr,
				"TEST client-state frame=%u id=%u cond=%s ind=%d sel=%d scale=%.3f mat=%.3f timing=%u hidden=%d\n",
				frame,
				static_cast<UnsignedInt>(obj->getID()),
				cond.c_str(),
				static_cast<Int>(drawable->getIndicatorColor()),
				drawable->isSelectable() ? 1 : 0,
				drawable->getInstanceScale(),
				drawable->getSecondMaterialPassOpacity(),
				drawable->getWeaponTimingDuration(),
				drawable->isDrawableEffectivelyHidden() ? 1 : 0);
		}
	});
}
}
#endif

namespace RetailTestCommands
{
void registerRetailClientStateTestCommands()
{
#if !RTS_GENERALS
	registerAction("client-state", dumpClientState);
#endif
}
}
