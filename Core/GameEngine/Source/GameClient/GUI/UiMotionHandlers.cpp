#include "GameClient/UiMotionHandlers.h"

#include "GameClient/UiMotion.h"

#include <algorithm>
#include <cstdlib>
#include <map>

namespace
{
	std::string child(std::string_view base, std::string_view name)
	{
		if (base.empty() || base == ".")
			return std::string(name);
		if (name.empty())
			return std::string(base);
		return std::string(base) + "/" + std::string(name);
	}

	std::string argAt(const UiMotionState &state, size_t index)
	{
		if (!state.args || index >= state.args->size())
			return {};
		return (*state.args)[index];
	}

	Real number(const std::string &text)
	{
		return std::strtof(text.c_str(), nullptr);
	}

	void stop(AptPlayer &player, const UiMotionState &state)
	{
		player.setPlaying(state.path, false);
	}

	void play(AptPlayer &player, const UiMotionState &state)
	{
		player.setPlaying(state.path, true);
	}

	void playChild(AptPlayer &player, const UiMotionState &state)
	{
		player.play(child(state.path, argAt(state, 0)), argAt(state, 1));
	}

	void playChildren(AptPlayer &player, const UiMotionState &state)
	{
		const std::string label = argAt(state, 0);
		for (size_t i = 1; state.args && i < state.args->size(); ++i)
			player.play(child(state.path, (*state.args)[i]), label);
	}

	void playChildIfSelected(AptPlayer &player, const UiMotionState &state)
	{
		player.play(child(state.path, argAt(state, 0)), state.selected ? argAt(state, 1) : argAt(state, 2));
	}

	void gotoByCount(AptPlayer &player, const UiMotionState &state)
	{
		player.play(child(state.path, argAt(state, 0)), argAt(state, 1) + std::to_string(state.count));
	}

	void gotoNamedState(AptPlayer &player, const UiMotionState &state)
	{
		if (!state.label.empty())
			player.play(state.path, state.label);
	}

	void setCounter(AptPlayer &player, const UiMotionState &state)
	{
		for (size_t i = 0; state.args && i + 1 < state.args->size(); i += 2)
			player.setVariable(state.path, (*state.args)[i], number((*state.args)[i + 1]));
	}

	void clearFlag(AptPlayer &player, const UiMotionState &state)
	{
		player.setVariable(state.path, argAt(state, 0), 0);
	}

	void decrementCounter(AptPlayer &player, const UiMotionState &state)
	{
		const std::string name = argAt(state, 0);
		player.setVariable(state.path, name, player.variable(state.path, name).value_or(0) - 1);
	}

	void loopWhileCounter(AptPlayer &player, const UiMotionState &state)
	{
		if (player.variable(state.path, argAt(state, 0)).value_or(0) > 0)
			player.play(state.path, argAt(state, 1));
	}

	void decrementLoopCounter(AptPlayer &player, const UiMotionState &state)
	{
		const std::string name = argAt(state, 0);
		const Real next = player.variable(state.path, name).value_or(0) - 1;
		player.setVariable(state.path, name, next);
		player.play(state.path, next > 0 ? argAt(state, 1) : argAt(state, 2));
	}

	void fadeLoop(AptPlayer &player, const UiMotionState &state)
	{
		const bool again = player.variable(state.path, argAt(state, 0)).value_or(0) > 0;
		if (again)
			player.play(state.path, argAt(state, 1));
		else if (argAt(state, 2) == "stop")
			player.setPlaying(state.path, false);
		else
			player.play(state.path, argAt(state, 2));
	}

	void fadeStep(AptPlayer &player, const UiMotionState &state)
	{
		const std::string counter = argAt(state, 0);
		const Real step = player.variable(state.path, argAt(state, 1)).value_or(0);
		player.setVariable(state.path, counter, std::max<Real>(0, player.variable(state.path, counter).value_or(0) - step));
	}

	void alphaRamp(AptPlayer &player, const UiMotionState &state)
	{
		player.startAlphaRamp(child(state.path, argAt(state, 0)), number(argAt(state, 3)), number(argAt(state, 1)), number(argAt(state, 2)));
	}

	void notifyThenGoto(AptPlayer &player, const UiMotionState &state)
	{
		player.play(state.path, argAt(state, 1));
	}

	std::string parentOf(std::string_view path)
	{
		if (path.empty() || path == ".")
			return {};
		const size_t slash = path.rfind('/');
		if (slash == std::string_view::npos)
			return {};
		return std::string(path.substr(0, slash));
	}

	void stopThenCallback(AptPlayer &player, const UiMotionState &state)
	{
		player.setPlaying(state.path, false);
	}

	void playSound(AptPlayer &player, const UiMotionState &state)
	{
		player.emitSound(argAt(state, 0));
	}

	void buttonReleaseEnd(AptPlayer &player, const UiMotionState &state)
	{
		if (state.label == "stop")
		{
			player.setPlaying(state.path, false);
			return;
		}
		if (!state.label.empty())
		{
			player.play(state.path, state.label);
			return;
		}
		if (state.selected)
		{
			player.play(state.path, state.hovered ? argAt(state, 0) : argAt(state, 1));
			return;
		}
		player.setPlaying(state.path, false);
	}

	void playChildOnceThenStop(AptPlayer &player, const UiMotionState &state)
	{
		const bool initialized = player.variable(state.path, "Init").value_or(0) != 0;
		if (!initialized)
			player.setVariable(state.path, "Init", 1);
		player.play(child(state.path, argAt(state, 0)), initialized ? argAt(state, 2) : argAt(state, 1));
		player.setPlaying(state.path, false);
	}

	void playChildAndHideSiblings(AptPlayer &player, const UiMotionState &state)
	{
		player.play(child(state.path, argAt(state, 0)), argAt(state, 1));
		const std::string hideLabel = argAt(state, 2);
		const std::string parent = parentOf(state.path);
		for (size_t i = 3; state.args && i < state.args->size(); ++i)
			player.gotoAndStop(child(parent, (*state.args)[i]), hideLabel);
	}

	void gotoIfSelected(AptPlayer &player, const UiMotionState &state)
	{
		const std::string target = state.selected ? argAt(state, 0) : argAt(state, 1);
		if (target == "continue" || target.empty())
			return;
		if (target == "stop")
			player.setPlaying(state.path, false);
		else
			player.play(state.path, target);
	}

	void playChildrenIfEmptyLabel(AptPlayer &player, const UiMotionState &state)
	{
		if (!state.label.empty())
			return;
		const std::string label = argAt(state, 0);
		for (size_t i = 1; state.args && i < state.args->size(); ++i)
			player.play(child(state.path, (*state.args)[i]), label);
	}

	void playChildFrame(AptPlayer &player, const UiMotionState &state)
	{
		const Int frame = std::max<Int>(0, static_cast<Int>(number(argAt(state, 1))) - 1);
		player.gotoFrameAndPlay(child(state.path, argAt(state, 0)), frame);
	}

	void waitFrames(AptPlayer &player, const UiMotionState &state)
	{
		player.setVariable(state.path, argAt(state, 0), number(argAt(state, 1)));
		player.setPlaying(state.path, false);
	}

	void triggerDriven(AptPlayer &, const UiMotionState &)
	{
	}

	const std::map<std::string, UiMotionHandler, std::less<>> &registry()
	{
		static const std::map<std::string, UiMotionHandler, std::less<>> handlers = {
			{"Stop", stop}, {"Play", play}, {"PlayChild", playChild}, {"PlayChildren", playChildren},
			{"PlayChildIfSelected", playChildIfSelected}, {"GotoByCount", gotoByCount}, {"GotoNamedState", gotoNamedState},
			{"SetCounter", setCounter}, {"ClearFlag", clearFlag}, {"DecrementCounter", decrementCounter},
			{"LoopWhileCounter", loopWhileCounter}, {"DecrementLoopCounter", decrementLoopCounter},
			{"FadeLoop", fadeLoop}, {"FadeStep", fadeStep}, {"AlphaRamp", alphaRamp},
			{"NotifyThenGoto", notifyThenGoto}, {"StopThenCallback", stopThenCallback},
			{"PlaySound", playSound}, {"ButtonReleaseEnd", buttonReleaseEnd},
			{"PlayChildOnceThenStop", playChildOnceThenStop}, {"PlayChildAndHideSiblings", playChildAndHideSiblings},
			{"GotoIfSelected", gotoIfSelected}, {"PlayChildrenIfEmptyLabel", playChildrenIfEmptyLabel},
			{"PlayChildFrame", playChildFrame}, {"WaitFrames", waitFrames},
			{"ChildLabelSetters", triggerDriven}, {"ButtonEventLabels", triggerDriven}, {"GlobeUiStack", triggerDriven},
		};
		return handlers;
	}
}

const UiMotionHandler *UiMotionHandlers::find(std::string_view name)
{
	const auto found = registry().find(name);
	return found == registry().end() ? nullptr : &found->second;
}

bool UiMotionHandlers::isTriggerDriven(std::string_view name)
{
	return name == "ChildLabelSetters" || name == "ButtonEventLabels" || name == "GlobeUiStack";
}

AptPlayer::ScriptedHook UiMotionHandlers::hookFor(std::function<UiMotionState(std::string_view)> provider)
{
	return [provider](AptPlayer &player, std::string_view movie, std::string_view path, Int frame) {
		const UiMotionBinding *binding = UiMotion::findBinding(movie, path, frame);
		if (!binding)
			return;
		const UiMotionHandler *handler = find(binding->handler);
		if (!handler)
			return;
		UiMotionState state = provider(path);
		state.path = path;
		state.args = &binding->args;
		(*handler)(player, state);
	};
}

AptPlayer::ScriptedHook UiMotionHandlers::hookFor(std::function<UiMotionState()> provider)
{
	return hookFor([provider](std::string_view) { return provider(); });
}
