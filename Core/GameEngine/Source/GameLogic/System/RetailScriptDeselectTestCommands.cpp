#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if RTS_ZEROHOUR
#include <cstdio>

#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/Object.h"
#include "GameLogic/ScriptConditions.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"

namespace
{
void deselect(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit)
		return;
	ctx.selectObject(unit);
	const Int before = TheInGameUI->getSelectCount();
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(506);
	if (type >= 0)
	{
		auto *action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
		TheScriptEngine->friend_executeAction(action);
		deleteInstance(action);
	}
	RetailTestCommands::deferAfterDrain([frame = ctx.frame, before]()
	{
		std::fprintf(stderr, "TEST script-deselect frame=%u before=%d after=%d\n",
			frame, before, TheInGameUI->getSelectCount());
	});
}

void restoreTwice(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit || !unit->getDrawable())
		return;
	ctx.selectObject(unit);
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::PreserveSelection, unit->getID()});
	TheInGameUI->deselectDrawable(unit->getDrawable());
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::RestoreSelection, unit->getID(), 0, INVALID_DRAWABLE_ID});
	TheGameLogic->postInGameUIFeedback({InGameUIFeedback::Kind::RestoreSelection, unit->getID(), 0, INVALID_DRAWABLE_ID});
	RetailTestCommands::deferAfterDrain([frame = ctx.frame, id = unit->getID()]()
	{
		const Object *current = TheGameLogic->findObjectByID(id);
		const Drawable *draw = current ? current->getDrawable() : nullptr;
		std::fprintf(stderr, "TEST selection-restore-twice frame=%u selected=%d\n", frame, draw && draw->isSelected() ? 1 : 0);
	});
}

void deselectCondition(const RetailTestCommands::Context &ctx)
{
	Object *unit = ctx.requireObject();
	if (!unit || !TheScriptConditions || !TheScriptEngine || !TheInGameUI)
		return;
	const AsciiString unitName("SelectSameFrameFixtureUnit");
	unit->setName(unitName);
	ctx.selectObject(unit);
	const GameMode prevMode = TheGameLogic->getGameMode();
	TheGameLogic->setGameMode(GAME_SINGLE_PLAYER);
	auto *cond = newInstance(Condition)(Condition::NAMED_SELECTED);
	cond->getParameter(0)->friend_setString(unitName);
	const Bool before = TheScriptConditions->evaluateCondition(cond);
	auto *hideAction = newInstance(ScriptAction)(ScriptAction::HIDE_UI);
	TheScriptEngine->friend_executeAction(hideAction);
	deleteInstance(hideAction);
	const Int type = ScriptEngine::findRotwkActionByRetailIndex(506);
	if (type >= 0)
	{
		auto *action = newInstance(ScriptAction)(static_cast<ScriptAction::ScriptActionType>(type));
		TheScriptEngine->friend_executeAction(action);
		deleteInstance(action);
	}
	const Bool after = TheScriptConditions->evaluateCondition(cond);
	const Bool uiHiddenMid = TheInGameUI->isScriptUiHidden();
	deleteInstance(cond);
	TheGameLogic->setGameMode(prevMode);
	auto *showAction = newInstance(ScriptAction)(ScriptAction::SHOW_UI);
	TheScriptEngine->friend_executeAction(showAction);
	deleteInstance(showAction);
	std::fprintf(stderr, "TEST script-deselect-condition frame=%u before=%d after=%d uiHiddenMid=%d\n",
		ctx.frame, before, after, uiHiddenMid);
}
}
#endif

namespace RetailTestCommands
{
void registerRetailScriptDeselectTestCommands()
{
#if RTS_ZEROHOUR
	registerAction("script-deselect", deselect);
	registerAction("script-deselect-condition", deselectCondition);
	registerAction("selection-restore-twice", restoreTwice);
#endif
}
}
