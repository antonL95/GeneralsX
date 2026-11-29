#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include "Common/Player.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/Object.h"
#include <cstdio>
#include <vector>

namespace
{
void probeThreatAdmission(const RetailTestCommands::Context& ctx)
{
	const Object* member = ctx.requireObject(true);
	const Object* target = ctx.findTarget(ctx.argument, true);
	const Player* owner = member ? member->getControllingPlayer() : nullptr;
	if (!owner || !target)
		return;
	const std::vector<const Object*> team{member};
	const AISkirmishPlayer::RetailThreatAdmission admission =
		AISkirmishPlayer::evaluateRetailThreatAdmission(*owner, *target, team);
	std::fprintf(stderr, "TEST skirmish-threat-admit frame=%u index=%d admitted=%d site=%d required=%.3f strength=%.3f\n",
		ctx.frame, ctx.ordinal, admission.admitted, admission.battleSite, admission.required, admission.strength);
}

void probeThreatScan(const RetailTestCommands::Context& ctx)
{
	const Object* member = ctx.requireObject(true);
	const Object* target = ctx.findTarget(ctx.argument, true);
	Player* owner = member ? member->getControllingPlayer() : nullptr;
	auto* ai = owner ? dynamic_cast<AISkirmishPlayer*>(owner->getAIPlayer()) : nullptr;
	if (!ai || !target)
	{
		std::fprintf(stderr, "TEST skirmish-threat-scan frame=%u index=%d ai=0\n", ctx.frame, ctx.ordinal);
		return;
	}
	std::fprintf(stderr, "TEST skirmish-threat-scan frame=%u index=%d total=%.3f\n", ctx.frame, ctx.ordinal,
		ai->probeRetailThreatScan(*target->getPosition(), ctx.frame));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailThreatAdmissionTestCommands()
{
#if !RTS_GENERALS
	registerAction("skirmish-threat-admit", probeThreatAdmission);
	registerAction("skirmish-threat-scan", probeThreatScan);
#endif
}
}
