#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "Common/Player.h"
#include "Common/Team.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"

namespace
{
void enter(const RetailTestCommands::Context& ctx)
{
	Object* container = ctx.requireObject();
	Object* rider = ctx.findTarget();
	if (!container || !rider || !container->getContain())
		return;
	Team* original = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(container->getTeam()->getPrototype()));
	container->setTeam(original);
	container->getContain()->addToContain(rider);
	const Bool left = container->getTeam() != original;
	std::fprintf(stderr, "TEST original-team-enter frame=%u left=%d count=%u\n", ctx.frame, left,
		container->getContain()->getContainCount());
	if (left)
		deleteInstance(original);
}

void leave(const RetailTestCommands::Context& ctx)
{
	Object* container = ctx.requireObject();
	Object* rider = ctx.findTarget();
	if (!container || !rider || !container->getContain())
		return;
	container->getContain()->removeFromContain(rider);
	std::fprintf(stderr, "TEST original-team-leave frame=%u kept=%d count=%u\n", ctx.frame,
		container->getTeam() == rider->getControllingPlayer()->getDefaultTeam(), container->getContain()->getContainCount());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailOriginalTeamTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("original-team-enter", enter);
	registerAction("original-team-leave", leave);
#endif
}
}
