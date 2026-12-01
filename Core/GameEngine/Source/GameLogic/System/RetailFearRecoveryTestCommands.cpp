#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LuaLogicBindings.h"
#include "GameLogic/LuaState.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"

namespace
{
constexpr auto probes = R"(
function ProbeFearQuick(self, other)
    ObjectEnterFearState(self, other, true)
end

function ProbeFearNormal(self, other)
    ObjectEnterFearState(self, other, false)
end
)";

struct ProbeArguments
{
	const Object* self;
	const Object* other;
};

int pushProbeArguments(lua_State* state, void* data)
{
	const auto& args = *static_cast<const ProbeArguments*>(data);
	pushLuaObject(state, args.self);
	pushLuaObject(state, args.other);
	return 2;
}

void enterFear(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject(true);
	const std::string_view argument(ctx.argument);
	const auto separator = argument.find(',');
	if (!object || separator == std::string_view::npos)
		return;
	const Object* source = ctx.findTarget(argument.substr(0, separator), true);
	const bool quick = argument.substr(separator + 1) == "true";
	if (!source)
		return;
	LuaState lua;
	bindLogicLua(lua);
	ProbeArguments args{object, source};
	const bool ok = lua.load(probes, "fear-recovery") &&
		lua.call(quick ? "ProbeFearQuick" : "ProbeFearNormal", pushProbeArguments, &args);
	const auto* ai = object->getAI();
	std::fprintf(stderr, "TEST fear flag frame=%u unit=%s:%d quick=%d ok=%d afraid=%d state=%d temp=%d set=%d goalcell=%d\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, quick, ok,
		object->getLogicModelConditions().test(MODELCONDITION_EMOTION_AFRAID),
		ai ? static_cast<int>(ai->getCurrentStateID()) : -1, ai ? static_cast<int>(ai->getTemporaryStateID()) : -1,
		ai ? static_cast<int>(ai->getCurLocomotorSetType()) : -1,
		ai ? ai->getPathfindGoalCell()->x : -1);
}

void logRecovery(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	const auto* ai = object ? object->getAI() : nullptr;
	if (!ai)
		return;
	const Coord3D& position = *object->getPosition();
	const Coord3D* goal = ai->getGoalPosition();
	const UnsignedInt deadline = ai->getRetailFearDeadline();
	const UnsignedInt waitEnd = ai->getRetailScriptedFearWaitEnd();
	std::fprintf(stderr,
		"TEST fear recovery frame=%u unit=%s:%d state=%d temp=%d fear=%u wait=%u x=%.3f y=%.3f goalx=%.3f goaly=%.3f afraid=%d moving=%d set=%d angle=%.3f\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, static_cast<int>(ai->getCurrentStateID()),
		static_cast<int>(ai->getTemporaryStateID()), deadline > ctx.frame ? deadline - ctx.frame : 0,
		waitEnd > ctx.frame ? waitEnd - ctx.frame : 0, position.x, position.y, goal->x, goal->y,
		object->getLogicModelConditions().test(MODELCONDITION_EMOTION_AFRAID),
		object->getLogicModelConditions().test(MODELCONDITION_MOVING),
		static_cast<int>(ai->getCurLocomotorSetType()), object->getOrientation());
}

void probeLock(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject(true);
	auto* ai = object ? object->getAI() : nullptr;
	if (!ai)
		return;
	const Bool held = ai->isTemporaryStateHeld();
	const int before = static_cast<int>(ai->getTemporaryStateID());
	ai->joinTeam();
	std::fprintf(stderr, "TEST fear lock frame=%u unit=%s:%d held=%d before=%d after=%d afraid=%d\n",
		ctx.frame, object->getTemplate()->getName().str(), ctx.ordinal, held, before,
		static_cast<int>(ai->getTemporaryStateID()), object->getLogicModelConditions().test(MODELCONDITION_EMOTION_AFRAID));
}

void turnAway(const RetailTestCommands::Context& ctx)
{
	if (Object* object = ctx.requireObject(true))
		object->setOrientation(0.0f);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailFearRecoveryTestCommands()
{
#if !RTS_GENERALS
	registerAction("fear-flag-enter", enterFear);
	registerAction("fear-recovery-state", logRecovery);
	registerAction("fear-lock-probe", probeLock);
	registerAction("fear-turn", turnAway);
#endif
}
}
