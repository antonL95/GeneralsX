#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>

#include "Common/Player.h"
#include "Common/Team.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
const char* const counterName = "SequentialStopFixtureCounter";
Script* s_stopScript = nullptr;
Script* s_countScript = nullptr;
ObjectID s_otherID = INVALID_ID;
Team* s_team = nullptr;

ScriptAction* actionNamed(const char* name)
{
	for (Int i = 0; i < ScriptEngine::getActionTemplateCount(); ++i)
		if (TheScriptEngine->getActionTemplate(i)->m_internalName == name)
			return newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(i));
	return nullptr;
}

ScriptAction* countAction()
{
	ScriptAction* action = actionNamed("INCREMENT_COUNTER");
	action->getParameter(0)->friend_setInt(1);
	action->getParameter(1)->friend_setString(counterName);
	return action;
}

Script* scriptWith(const char* name, ScriptAction* first, ScriptAction* second)
{
	Script* script = newInstance(Script);
	script->setName(name);
	first->setNextAction(second);
	script->setAction(first);
	return script;
}

void append(Script* script, Object* object, Team* team)
{
	SequentialScript* sequence = newInstance(SequentialScript);
	sequence->m_scriptToExecuteSequentially = script;
	sequence->m_objectID = object ? object->getID() : INVALID_ID;
	sequence->m_teamToExecOnID = team ? team->getID() : TEAM_ID_INVALID;
	sequence->m_timesToLoop = 0;
	TheScriptEngine->appendSequentialScript(sequence);
	deleteInstance(sequence);
}

void start(const RetailTestCommands::Context& ctx, Bool forTeam)
{
	Object* stopped = ctx.requireObject();
	Object* other = ctx.findTarget();
	if (!stopped || !other)
		return;
	ScriptAction* stop = actionNamed(forTeam ? "TEAM_STOP_SEQUENTIAL_SCRIPT" : "UNIT_STOP_SEQUENTIAL_SCRIPT");
	stop->getParameter(0)->friend_setString(forTeam ? "<This Team>" : "<This Object>");
	stop->setNextAction(countAction());
	s_stopScript = scriptWith("SequentialStopFixtureStop", countAction(), stop);
	s_countScript = scriptWith("SequentialStopFixtureCount", countAction(), nullptr);
	Object* object = forTeam ? nullptr : stopped;
	s_otherID = other->getID();
	if (forTeam)
	{
		s_team = TheTeamFactory->createTemporaryTeam(const_cast<TeamPrototype*>(stopped->getTeam()->getPrototype()));
		stopped->setTeam(s_team);
	}
	Team* team = s_team;
	append(s_stopScript, object, team);
	append(s_countScript, object, team);
	append(s_countScript, other, nullptr);
}

void startUnit(const RetailTestCommands::Context& ctx)
{
	start(ctx, FALSE);
}

void startTeam(const RetailTestCommands::Context& ctx)
{
	start(ctx, TRUE);
}

void probe(const RetailTestCommands::Context& ctx)
{
	std::fprintf(stderr, "TEST sequential-stop frame=%u count=%d\n", ctx.frame, TheScriptEngine->getCounterValue(counterName));
	Object* stopped = ctx.requireObject();
	TheScriptEngine->removeAllSequentialScripts(stopped);
	TheScriptEngine->removeAllSequentialScripts(TheGameLogic->findObjectByID(s_otherID));
	if (s_team)
	{
		TheScriptEngine->removeAllSequentialScripts(s_team);
		if (stopped)
			stopped->setTeam(stopped->getControllingPlayer()->getDefaultTeam());
		deleteInstance(s_team);
		s_team = nullptr;
	}
	s_otherID = INVALID_ID;
	deleteInstance(s_stopScript);
	deleteInstance(s_countScript);
	s_stopScript = nullptr;
	s_countScript = nullptr;
}
}

namespace RetailTestCommands
{
void registerRetailSequentialStopTestCommands()
{
	registerSceneReset([] {
		s_stopScript = nullptr;
		s_countScript = nullptr;
		s_otherID = INVALID_ID;
		s_team = nullptr;
	});
	registerAction("sequential-stop-unit", startUnit);
	registerAction("sequential-stop-team", startTeam);
	registerAction("sequential-stop-probe", probe);
}
}
