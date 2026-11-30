#include "PreRTS.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/RetailTestCommands.h"
#include <cstdio>
#include <string>
#include <string_view>

#if !RTS_GENERALS
namespace
{
bool matches(std::string_view filter, const char* value)
{
	return filter.empty() || filter == "*" || stricmp(std::string(filter).c_str(), value) == 0;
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
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		const Player* owner = obj->getControllingPlayer();
		const char* templateName = obj->getTemplate()->getName().str();
		if (!matches(ctx.targetName, templateName))
			continue;
		const char* ownerName = owner ? TheNameKeyGenerator->keyToName(owner->getPlayerNameKey()).str() : "";
		if (!matches(ctx.playerName, ownerName))
			continue;
		const Coord3D* pos = obj->getPosition();
		const BodyModuleInterface* body = obj->getBodyModule();
		const AIUpdateInterface* ai = obj->getAI();
		std::fprintf(out, "%s%u\t%u\t%s\towner=%d\tpos=%.4f,%.4f,%.4f\theading=%.4f\thealth=%.4f\tmaxhealth=%.4f\taistate=%d\n",
			path ? "" : "PROBE\t", ctx.frame, static_cast<UnsignedInt>(obj->getID()), templateName, owner ? owner->getPlayerIndex() : -1,
			pos->x, pos->y, pos->z, obj->getOrientation(), body ? body->getHealth() : 0.0f,
			body ? body->getMaxHealth() : 0.0f, ai ? static_cast<Int>(ai->getAIStateType()) : -1);
	}
	if (path)
		std::fclose(out);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailProbeWorldTestCommands()
{
#if !RTS_GENERALS
	registerAction("probe-world", dumpWorld);
#endif
}
}
