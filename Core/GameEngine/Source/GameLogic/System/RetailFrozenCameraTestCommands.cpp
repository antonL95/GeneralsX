#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>
#include <cstdlib>

#include "GameClient/View.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
void rotateFrozen(const RetailTestCommands::Context &ctx)
{
	auto *rotate = newInstance(ScriptAction)(ScriptAction::ROTATE_CAMERA);
	rotate->getParameter(0)->friend_setReal(0.25f);
	rotate->getParameter(1)->friend_setReal(static_cast<Real>(std::atof(ctx.argument)));
	rotate->getParameter(2)->friend_setReal(0.0f);
	rotate->getParameter(3)->friend_setReal(0.0f);
	TheScriptEngine->friend_executeAction(rotate);
	deleteInstance(rotate);

	auto *freeze = newInstance(ScriptAction)(ScriptAction::CAMERA_MOD_FREEZE_TIME);
	TheScriptEngine->friend_executeAction(freeze);
	deleteInstance(freeze);
	RetailTestCommands::deferAfterDrain([frame = ctx.frame]()
	{
		std::fprintf(stderr, "TEST frozen-camera start frame=%u frozen=%d moving=%d\n", frame,
			TheTacticalView->isTimeFrozen(), !TheTacticalView->isCameraMovementFinished());
	});
}

void probeFrozen(const RetailTestCommands::Context &ctx)
{
	std::fprintf(stderr, "TEST frozen-camera end frame=%u frozen=%d moving=%d angle=%.4f\n", ctx.frame,
		TheTacticalView->isTimeFrozen(), !TheTacticalView->isCameraMovementFinished(), TheTacticalView->getAngle());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailFrozenCameraTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("frozen-camera-rotate", rotateFrozen);
	registerAction("frozen-camera-probe", probeFrozen);
#endif
}
}
