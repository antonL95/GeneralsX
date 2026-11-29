#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#if !RTS_GENERALS
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>

#include "Common/MessageStream.h"
#include "GameClient/CommandXlat.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Drawable.h"
#include "GameClient/InGameUI.h"
#include "GameClient/Keyboard.h"
#include "GameLogic/Object.h"

namespace
{
class IdleKeyboard final : public Keyboard
{
	Bool getCapsState() override { return FALSE; }
	void getKey(KeyboardIO* key) override { key->key = KEY_NONE; }
};

GameMessage* lastMessage()
{
	GameMessage* last = nullptr;
	for (GameMessage* message = TheMessageStream->getFirstMessage(); message; message = message->next())
		last = message;
	return last;
}

GameMessage* firstAfter(GameMessage* mark)
{
	return mark ? mark->next() : TheMessageStream->getFirstMessage();
}

Bool isNetworkMessage(GameMessage::Type type)
{
	return type > GameMessage::MSG_BEGIN_NETWORK_MESSAGES && type < GameMessage::MSG_END_NETWORK_MESSAGES;
}

void contextOnce(const RetailTestCommands::Context& ctx)
{
	Object* source = ctx.requireObject(true);
	if (!source || !source->getDrawable())
		return;
	const char* separator = std::strchr(ctx.argument, '@');
	const std::string_view spec = separator ? std::string_view(separator + 1) : std::string_view(ctx.argument);
	const CommandButton* button = separator ?
		TheRetailCommandCatalog->findCommandButton(AsciiString(std::string(ctx.argument, separator).c_str())) : nullptr;
	if (separator && !button)
		return;
	const Bool ground = spec == "-";
	Object* target = ground ? nullptr : ctx.findTarget(spec, true);
	if (!ground && (!target || !target->getDrawable()))
	{
		std::fprintf(stderr, "TEST frame %u: context-once target %s missing\n", ctx.frame, ctx.argument);
		return;
	}
	ctx.selectObject(source);
	IdleKeyboard idleKeyboard;
	Keyboard* keyboard = std::exchange(TheKeyboard, TheKeyboard ? TheKeyboard : &idleKeyboard);
	Drawable* draw = target ? target->getDrawable() : nullptr;
	const Coord3D point = target ? *target->getPosition() : ctx.groundLocation();
	CommandTranslator translator;
	if (GameMessage* group = lastMessage(); group && group->getType() == GameMessage::MSG_CREATE_SELECTED_GROUP)
		static_cast<GameMessageTranslator&>(translator).translateGameMessage(group);

	TheInGameUI->setGUICommand(button);
	GameMessage* mark = lastMessage();
	translator.evaluateContextCommand(draw, &point, CommandTranslator::DO_HINT);
	Int hints = 0;
	for (GameMessage* message = firstAfter(mark); message; message = message->next())
		++hints;

	TheInGameUI->setGUICommand(button);
	mark = lastMessage();
	const GameMessage::Type result = translator.evaluateContextCommand(draw, &point, CommandTranslator::DO_COMMAND);
	TheInGameUI->setGUICommand(nullptr);
	TheKeyboard = keyboard;
	Int commands = 0;
	std::string sent;
	for (GameMessage* message = firstAfter(mark); message; message = message->next())
	{
		if (!isNetworkMessage(message->getType()))
			continue;
		++commands;
		if (!sent.empty())
			sent += ',';
		sent += GameMessage::getCommandTypeAsString(message->getType());
	}
	std::fprintf(stderr, "TEST context-once frame=%u unit=%s result=%s commands=%d hints=%d sent=%s\n", ctx.frame,
		ctx.targetName, GameMessage::getCommandTypeAsString(result), commands, hints, sent.empty() ? "-" : sent.c_str());
}
}
#endif

namespace RetailTestCommands
{
void registerRetailContextOnceTestCommands()
{
#if !RTS_GENERALS
	registerAction("context-once", contextOnce);
#endif
}
}
