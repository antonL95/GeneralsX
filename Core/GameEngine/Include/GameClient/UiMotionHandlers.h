#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "GameClient/AptPlayer.h"

struct UiMotionState
{
	bool hovered = false;
	bool pressed = false;
	bool enabled = true;
	bool selected = false;
	Int count = 0;
	Real cooldown = 0;
	std::string_view label;
	std::string_view path;
	const std::vector<std::string> *args = nullptr;
};

using UiMotionHandler = std::function<void(AptPlayer &player, const UiMotionState &state)>;

namespace UiMotionHandlers
{
	const UiMotionHandler *find(std::string_view name);
	bool isTriggerDriven(std::string_view name);
	AptPlayer::ScriptedHook hookFor(std::function<UiMotionState()> provider);
	AptPlayer::ScriptedHook hookFor(std::function<UiMotionState(std::string_view)> provider);
}
