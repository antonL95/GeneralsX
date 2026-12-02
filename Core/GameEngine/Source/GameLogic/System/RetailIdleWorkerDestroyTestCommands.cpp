#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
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
	std::fprintf(stderr, "TEST idle-worker-destroy frame=%u added=%d\n", ctx.frame, added);
}

void probeIdleWorkers(const RetailTestCommands::Context& ctx)
{
	std::fprintf(stderr, "TEST idle-worker-destroy probe frame=%u listed=%d\n", ctx.frame,
		TheInGameUI->getIdleWorkerCount());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailIdleWorkerDestroyTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("idle-worker-destroy", destroyIdleWorker);
	registerAction("idle-worker-destroy-probe", probeIdleWorkers);
#endif
}
}
