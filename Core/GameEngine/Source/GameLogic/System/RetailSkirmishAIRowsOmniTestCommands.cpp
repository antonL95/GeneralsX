#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include "Common/Dict.h"
#include "Common/Money.h"
#include "Common/Player.h"
#include "Common/Team.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/WellKnownKeys.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/ProductionUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/SidesList.h"
#include <cstdio>

namespace
{
Bool teamHealthIsPercent(Team* team, Int percent)
{
	const Int type = ScriptEngine::findRotwkConditionByRetailIndex(174);
	if (type < 0)
		return FALSE;
	auto* condition = newInstance(Condition)(static_cast<Condition::ConditionType>(type));
	condition->getParameter(0)->friend_setString("<This Team>");
	condition->getParameter(1)->friend_setInt(2);
	condition->getParameter(2)->friend_setInt(percent);
	auto* clause = newInstance(OrCondition);
	clause->setFirstAndCondition(condition);
	auto* script = newInstance(Script);
	script->setOrCondition(clause);
	const Bool result = TheScriptEngine->evaluateConditions(script, team);
	deleteInstance(script);
	return result;
}

void formerMemberHealth(const RetailTestCommands::Context& ctx)
{
	Object* horde = ctx.requireObject();
	ContainModuleInterface* contain = horde ? horde->getContain() : nullptr;
	const auto* members = contain ? contain->getContainedItemsList() : nullptr;
	if (!members || members->empty())
		return;
	Object* member = members->front();
	contain->removeFromContain(member);
	Team* original = member->getTeam();
	Team* team = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(original->getPrototype()));
	member->setTemporaryTeam(team);
	const Bool empty = teamHealthIsPercent(team, 0);
	member->setTemporaryTeam(original);
	deleteInstance(team);
	std::fprintf(stderr, "TEST skirmish-omni former-member frame=%u contained=%d member=%d uncounted=%d\n", ctx.frame,
		member->getContainedBy() != nullptr, member->testStatus(OBJECT_STATUS_HORDE_MEMBER) ? 1 : 0, empty);
}

void buildRankedTeam(const RetailTestCommands::Context& ctx)
{
	Object* factory = ctx.requireObject();
	Player* player = factory ? factory->getControllingPlayer() : nullptr;
	if (!player || !player->getAIPlayer())
	{
		std::fprintf(stderr, "TEST skirmish-omni team frame=%u ai=0\n", ctx.frame);
		return;
	}
	const AsciiString name("SkirmishOmniRankedTeam");
	Dict data;
	data.setAsciiString(TheKey_teamUnitType1, ctx.argument);
	data.setInt(TheKey_teamUnitMinCount1, 1);
	data.setInt(TheKey_teamUnitMaxCount1, 1);
	data.setInt(TheKey_teamUnitExperienceLevel1, 3);
	data.setAsciiString(TheKey_teamUnitUpgradeList1, "Upgrade_SkirmishOmniFirst Upgrade_SkirmishOmniSecond");
	TheTeamFactory->initTeam(name, player->getPlayerName(), TRUE, &data);
	player->addToBuildList(factory);
	player->setCanBuildUnits(TRUE);
	player->buildSpecificTeam(TheTeamFactory->findTeamPrototype(name));
	std::fprintf(stderr, "TEST skirmish-omni team frame=%u ai=1\n", ctx.frame);
}

void printRankedUnit(const RetailTestCommands::Context& ctx)
{
	const Object* unit = ctx.requireObject();
	if (!unit)
		return;
	const UpgradeTemplate* first = TheUpgradeCenter->findUpgrade("Upgrade_SkirmishOmniFirst");
	const UpgradeTemplate* second = TheUpgradeCenter->findUpgrade("Upgrade_SkirmishOmniSecond");
	std::fprintf(stderr, "TEST skirmish-omni ranked frame=%u team=%s rank=%d threatRank=%d first=%d second=%d\n", ctx.frame,
		unit->getTeam()->getName().str(), unit->getExperienceTracker()->getRank(), unit->getRetailThreatRank(),
		first && unit->hasUpgrade(first), second && unit->hasUpgrade(second));
}

const AsciiString hordeCreated("TeamProductionHordeCreated");
const AsciiString hordeTeam("TeamProductionHorde");
const AsciiString snapshotTeam("teamPlyrCivilian");

void installHordeOnCreate()
{
	if (TheScriptEngine->findScriptByName(hordeCreated) || !TheSidesList || !TheSidesList->getNumSides())
		return;
	ScriptList* list = TheSidesList->getSideInfo(0)->getScriptList();
	if (!list)
		return;
	auto* increment = newInstance(ScriptAction)(ScriptAction::INCREMENT_COUNTER);
	increment->getParameter(0)->friend_setInt(1);
	increment->getParameter(1)->friend_setString(hordeCreated);
	auto* clause = newInstance(OrCondition);
	clause->setFirstAndCondition(newInstance(Condition)(Condition::CONDITION_TRUE));
	auto* script = newInstance(Script);
	script->setName(hordeCreated);
	script->setOneShot(FALSE);
	script->setSubroutine(TRUE);
	script->setOrCondition(clause);
	script->setAction(increment);
	list->addScript(script, 0);
}

void queueRankedHorde(const RetailTestCommands::Context& ctx, Bool snapshot)
{
	Object* factory = ctx.requireObject();
	Player* owner = factory ? factory->getControllingPlayer() : nullptr;
	if (!owner || !owner->getAIPlayer())
		return;
	Dict team;
	team.setAsciiString(TheKey_teamOnCreateScript, hordeCreated);
	team.setAsciiString(TheKey_teamUnitType1, ctx.argument);
	team.setInt(TheKey_teamUnitMinCount1, snapshot ? 2 : 1);
	team.setInt(TheKey_teamUnitMaxCount1, snapshot ? 2 : 1);
	team.setInt(TheKey_teamUnitExperienceLevel1, 3);
	team.setAsciiString(TheKey_teamUnitUpgradeList1, "Upgrade_TeamProductionHorde");
	TeamPrototype* prototype;
	if (snapshot)
	{
		prototype = TheTeamFactory->findTeamPrototype(snapshotTeam);
		if (!prototype)
		{
			std::fprintf(stderr, "TEST team-production snapshot team unavailable\n");
			return;
		}
		prototype->setControllingPlayer(owner);
		*const_cast<TeamTemplateInfo*>(prototype->getTemplateInfo()) = TeamTemplateInfo(&team);
	}
	else
	{
		installHordeOnCreate();
		TheTeamFactory->initTeam(hordeTeam, owner->getPlayerName(), TRUE, &team);
		prototype = TheTeamFactory->findTeamPrototype(hordeTeam);
	}
	owner->addToBuildList(factory);
	owner->setCanBuildUnits(TRUE);
	owner->buildSpecificTeam(prototype);
}

void buildRankedHorde(const RetailTestCommands::Context& ctx)
{
	queueRankedHorde(ctx, FALSE);
}

void buildRankedHordePair(const RetailTestCommands::Context& ctx)
{
	queueRankedHorde(ctx, TRUE);
}

void observeHordeProduction(const RetailTestCommands::Context& ctx)
{
	const Object* anchor = ctx.findObject();
	const HordeContain* horde = HordeContain::get(anchor);
	if (!horde)
		return;
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade("Upgrade_TeamProductionHorde");
	if (!upgrade)
		return;
	Int pending = 0;
	Int upgraded = 0;
	Int members = 0;
	Int ready = 0;
	for (const Object* member : *horde->getContainedItemsList())
	{
		++members;
		pending += horde->isPendingMember(member->getID());
		upgraded += member->hasUpgrade(upgrade);
		const AIUpdateInterface* ai = member->getAI();
		ready += ai && ai->isIdle();
	}
	std::fprintf(stderr, "TEST team-production frame=%u onCreate=%d rank=%d threatRank=%d upgrade=%d members=%d pending=%d ready=%d upgraded=%d\n",
		ctx.frame, TheScriptEngine->getCounterValue(hordeCreated), anchor->getExperienceTracker()->getRank(),
		anchor->getRetailThreatRank(), anchor->hasUpgrade(upgrade), members, pending, ready, upgraded);
	if (anchor->getTeam()->getName() == snapshotTeam)
		std::fprintf(stderr, "TEST team-production-open frame=%u open=%d members=%d\n",
			ctx.frame, anchor->getTeam()->isProductionOpen(), members);
}

void paidCastle(const RetailTestCommands::Context& ctx)
{
	Object* castle = ctx.requireObject();
	if (!castle)
		return;
	castle->setConstructionCostPaid(500);
	const Real before = castle->getRetailThreatValue();
	ProductionUpdateInterface* production = castle->getProductionUpdateInterface();
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade("Upgrade_SkirmishOmniFree");
	const Bool queued = production && upgrade && production->queueUpgrade(upgrade);
	std::fprintf(stderr, "TEST skirmish-omni castle frame=%u before=%.0f queued=%d\n", ctx.frame, before, queued);
}

void printCastle(const RetailTestCommands::Context& ctx)
{
	const Object* castle = ctx.requireObject();
	if (!castle)
		return;
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade("Upgrade_SkirmishOmniFree");
	std::fprintf(stderr, "TEST skirmish-omni castle frame=%u threat=%.0f upgraded=%d\n", ctx.frame,
		castle->getRetailThreatValue(), upgrade && castle->hasUpgrade(upgrade));
}

void printObjectId(const RetailTestCommands::Context& ctx)
{
	const Object* object = ctx.requireObject();
	if (object)
		std::fprintf(stderr, "TEST skirmish-omni id frame=%u name=%s id=%u\n", ctx.frame,
			object->getTemplate()->getName().str(), static_cast<unsigned>(object->getID()));
}
}
#endif

namespace RetailTestCommands
{
void registerRetailSkirmishAIRowsOmniTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("skirmish-omni-former-member", formerMemberHealth);
	registerAction("skirmish-omni-team", buildRankedTeam);
	registerAction("skirmish-omni-ranked", printRankedUnit);
	registerAction("skirmish-omni-castle-buy", paidCastle);
	registerAction("skirmish-omni-castle", printCastle);
	registerAction("skirmish-omni-id", printObjectId);
	registerAction("team-production-build", buildRankedHorde);
	registerAction("team-production-build-pair", buildRankedHordePair);
	registerAction("team-production-observe", observeHordeProduction);
#endif
}
}
