#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <algorithm>
#include <cstdio>

#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/AIStateMachine.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Object.h"

namespace
{
void probe(const RetailTestCommands::Context& ctx)
{
	const Object* source = ctx.requireObject();
	const HordeContain* horde = HordeContain::get(source);
	const auto* ai = source ? dynamic_cast<const HordeAIUpdate*>(source->getAI()) : nullptr;
	if (!horde || !ai)
		return;
	const auto& members = *horde->getContainedItemsList();
	const auto melee = std::count_if(members.begin(), members.end(), [](const Object* member) {
		return member->testStatus(OBJECT_STATUS_IS_MELEE_ATTACKING);
	});
	const auto attacking = std::count_if(members.begin(), members.end(), [](const Object* member) {
		const AIUpdateInterface* memberAI = member->getAI();
		return memberAI && (memberAI->getCurrentStateID() == AI_ATTACK_OBJECT || memberAI->getCurrentStateID() == AI_FORCE_ATTACK_OBJECT);
	});
	const Object* target = ai->getAttackTarget();
	std::fprintf(stderr, "TEST melee-relay frame=%u horde=%u contact=%d hordeMelee=%d meleeMembers=%d attackMembers=%d target=%u\n",
		ctx.frame, static_cast<unsigned>(source->getID()), ai->hasRecentContact() ? 1 : 0,
		source->testStatus(OBJECT_STATUS_IS_MELEE_ATTACKING) ? 1 : 0, static_cast<int>(melee), static_cast<int>(attacking),
		target ? static_cast<unsigned>(target->getID()) : 0U);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailMeleeContactRelayTestCommands()
{
#if !RTS_GENERALS
	registerAction("melee-relay-probe", probe);
#endif
}
}
