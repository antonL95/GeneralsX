#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LuaLogicBindings.h"
#include "GameLogic/LuaState.h"
#include "GameLogic/Object.h"

namespace
{
constexpr auto probe = R"(
function ProbeCaptureSide(self)
    print("capture side " .. tostring(ObjectCapturingObjectPlayerSide(self)))
end
)";

int pushFlag(lua_State* state, void* data)
{
	pushLuaObject(state, static_cast<const Object*>(data));
	return 1;
}

void logCaptor(const RetailTestCommands::Context& ctx)
{
	const Object* flag = ctx.requireObject(true);
	if (!flag)
		return;
	const Object* captor = TheGameLogic->findObjectByID(flag->getRetailCaptorID());
	const Drawable* draw = flag->getDrawable();
	std::fprintf(stderr, "TEST capture captor frame=%u flag=%d captor=%s start=%d\n", ctx.frame, ctx.ordinal,
		captor ? captor->getTemplate()->getName().str() : "none",
		draw && draw->getModelConditionFlags().test(MODELCONDITION_START_CAPTURE));
	std::fflush(stderr);
	LuaState lua;
	bindLogicLua(lua);
	if (lua.load(probe, "capture-captor"))
		lua.call("ProbeCaptureSide", pushFlag, const_cast<Object*>(flag));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailCaptureCaptorTestCommands()
{
#if !RTS_GENERALS
	registerAction("capture-captor-state", logCaptor);
#endif
}
}
