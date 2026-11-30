#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Object.h"

namespace
{
ObjectID s_hordeID = INVALID_ID;
ObjectID s_plainID = INVALID_ID;
ObjectID s_specialID = INVALID_ID;

void joinHordeMember(const RetailTestCommands::Context& ctx)
{
	Object* horde = ctx.requireObject(true);
	Object* special = ctx.findTarget(ctx.argument, true);
	ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	const auto* members = contain ? contain->getContainedItemsList() : nullptr;
	if (!special || !members || members->empty())
		return;
	s_hordeID = horde->getID();
	s_plainID = members->front()->getID();
	s_specialID = special->getID();
	contain->addToContain(special);
}

void removeHordeMembers(const RetailTestCommands::Context& ctx)
{
	Object* horde = TheGameLogic->findObjectByID(s_hordeID);
	ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	if (!contain)
		return;
	for (const ObjectID id : {s_plainID, s_specialID})
		if (Object* member = TheGameLogic->findObjectByID(id); member && member->getContainedBy() == horde)
			contain->removeFromContain(member);
}

void sampleHordeMemberStatus(const RetailTestCommands::Context& ctx)
{
	const Object* plain = TheGameLogic->findObjectByID(s_plainID);
	const Object* special = TheGameLogic->findObjectByID(s_specialID);
	if (!plain || !special)
		return;
	std::fprintf(stderr, "TEST horde-member-status %u plain=%d/%d special=%d/%d\n", ctx.frame,
		plain->getContainedBy() != nullptr, plain->testStatus(OBJECT_STATUS_HORDE_MEMBER),
		special->getContainedBy() != nullptr, special->testStatus(OBJECT_STATUS_HORDE_MEMBER));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailHordeMemberStatusTestCommands()
{
#if !RTS_GENERALS
	registerAction("horde-member-status-join", joinHordeMember);
	registerAction("horde-member-status-remove", removeHordeMembers);
	registerAction("horde-member-status-sample", sampleHordeMemberStatus);
#endif
}
}
