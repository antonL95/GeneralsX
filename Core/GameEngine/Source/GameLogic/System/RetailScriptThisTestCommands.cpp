#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "GameLogic/Object.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
Script* s_script = nullptr;

ScriptAction* actionNamed(const char* name)
{
	for (Int i = 0; i < ScriptEngine::getActionTemplateCount(); ++i)
		if (TheScriptEngine->getActionTemplate(i)->m_internalName == name)
			return newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(i));
	return nullptr;
}

void start(const RetailTestCommands::Context& ctx)
{
	Object* object = ctx.requireObject();
	ScriptAction* action = actionNamed("INCREMENT_COUNTER");
	if (!object || !action)
		return;
	action->getParameter(0)->friend_setInt(1);
	action->getParameter(1)->friend_setString("ScriptThisFixtureCounter");
	s_script = newInstance(Script);
	s_script->setName("ScriptThisFixture");
	s_script->setAction(action);
	SequentialScript* sequence = newInstance(SequentialScript);
	sequence->m_scriptToExecuteSequentially = s_script;
	sequence->m_objectID = object->getID();
	sequence->m_timesToLoop = 0;
	TheScriptEngine->appendSequentialScript(sequence);
	deleteInstance(sequence);
}

void probe(const RetailTestCommands::Context& ctx)
{
	std::fprintf(stderr, "TEST script-this frame=%u ran=%d object=%d\n", ctx.frame,
		TheScriptEngine->getCounterValue("ScriptThisFixtureCounter"), TheScriptEngine->getUnitNamed("<This Object>") != nullptr);
	TheScriptEngine->removeAllSequentialScripts(ctx.requireObject());
	deleteInstance(s_script);
	s_script = nullptr;
}
}
#endif

namespace RetailTestCommands
{
void registerRetailScriptThisTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("script-this-start", start);
	registerAction("script-this-probe", probe);
#endif
}
}
