#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"

namespace
{
void destroyIdleWorker(const RetailTestCommands::Context& ctx)
{
	Object* worker = ctx.requireObject();
	if (!worker)
		return;
	const Int before = TheInGameUI->getIdleWorkerCount();
	TheInGameUI->addIdleWorker(worker);
	const Int added = TheInGameUI->getIdleWorkerCount() - before;
	TheGameLogic->destroyObject(worker);
	const Int left = TheInGameUI->getIdleWorkerCount() - before;
	std::fprintf(stderr, "TEST idle-worker-destroy frame=%u added=%d left=%d\n", ctx.frame, added, left);
}
}

namespace RetailTestCommands
{
void registerRetailIdleWorkerDestroyTestCommands()
{
	registerAction("idle-worker-destroy", destroyIdleWorker);
}
}
