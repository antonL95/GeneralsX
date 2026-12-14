#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <cstdio>
#include <cstring>

#include "GameClient/Mouse.h"

namespace
{
void pushKind(Mouse::SyntheticMouseKind kind, Real x, Real y)
{
	if (!TheMouse)
		return;
	Mouse::setTestTraceEnabled(TRUE);
	TheMouse->pushSyntheticEvent(kind, x, y);
}

void scheduleAfter(Int delay, std::function<void()> fn)
{
	if (delay <= 0)
	{
		fn();
		return;
	}
	RetailTestCommands::watchClientFrames([left = delay, action = std::move(fn)]() mutable {
		if (left-- > 0)
			return true;
		action();
		return false;
	});
}

void sdlMouseCommand(const RetailTestCommands::Context &ctx)
{
	if (!TheMouse)
		return;
	Mouse::setTestTraceEnabled(TRUE);
	const Real x = ctx.position.x;
	const Real y = ctx.position.y;
	const Int delay = ctx.ordinal;

	if (std::strcmp(ctx.argument, "click") == 0)
	{
		Int step = 0;
		Int wait = delay;
		RetailTestCommands::watchClientFrames([x, y, step, wait]() mutable {
			if (wait > 0)
			{
				--wait;
				return true;
			}
			if (step == 0)
			{
				pushKind(Mouse::SyntheticMouseKind::Move, x, y);
				step = 1;
				wait = 6;
				return true;
			}
			if (step == 1)
			{
				pushKind(Mouse::SyntheticMouseKind::Down, x, y);
				step = 2;
				wait = 6;
				return true;
			}
			pushKind(Mouse::SyntheticMouseKind::Up, x, y);
			return false;
		});
		return;
	}

	Mouse::SyntheticMouseKind kind = Mouse::SyntheticMouseKind::Move;
	if (std::strcmp(ctx.argument, "move") == 0)
		kind = Mouse::SyntheticMouseKind::Move;
	else if (std::strcmp(ctx.argument, "down") == 0)
		kind = Mouse::SyntheticMouseKind::Down;
	else if (std::strcmp(ctx.argument, "up") == 0)
		kind = Mouse::SyntheticMouseKind::Up;
	else if (std::strcmp(ctx.argument, "double") == 0)
		kind = Mouse::SyntheticMouseKind::DoubleClick;
	else
	{
		std::fprintf(stderr, "TEST sdl-mouse unknown kind=%s\n", ctx.argument);
		std::fflush(stderr);
		return;
	}

	scheduleAfter(delay, [kind, x, y]() { pushKind(kind, x, y); });
}
}

namespace RetailTestCommands
{
void registerRetailSdlMouseTestCommands()
{
	registerAction("sdl-mouse", sdlMouseCommand);
}
}
