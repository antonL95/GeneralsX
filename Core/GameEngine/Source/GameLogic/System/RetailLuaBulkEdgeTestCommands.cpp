#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include "GameLogic/LuaDispatchProbe.h"

namespace
{
void reenterModelEvent(const RetailTestCommands::Context& ctx)
{
	if (Object* object = ctx.requireObject(true))
		triggerLuaModelEvent(*object, ctx.argument);
}
}

namespace RetailTestCommands
{
void registerRetailLuaBulkEdgeTestCommands()
{
	registerAction("lua-bulk-reenter-model", reenterModelEvent);
}
}
