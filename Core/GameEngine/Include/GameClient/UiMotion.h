#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "Precompiled/BaseTypes.h"

enum class UiMotionEvent { Enter, Leave, Press, Release, Disable, Enable, Show, Hide, Open, Close, State };

std::optional<UiMotionEvent> uiMotionEventFromName(std::string_view name);

struct UiMotionTrigger
{
	std::string screen;
	std::string movie;
	std::string path;
	UiMotionEvent event = UiMotionEvent::Enter;
	std::string label;
};

struct UiMotionBinding
{
	std::string screen;
	std::string movie;
	std::string path;
	Int frame = 0;
	std::string handler;
	std::vector<std::string> args;
};

class UiMotion
{
public:
	static UiMotion &instance();

	static const UiMotionTrigger *find(std::string_view screen, std::string_view element, UiMotionEvent event);
	static const UiMotionBinding *findBinding(std::string_view movie, std::string_view path, Int frame);

	bool parse(std::string_view text, std::string &error);
	void clear();
	size_t triggerCount() const { return m_triggers.size(); }
	size_t bindingCount() const { return m_bindings.size(); }

	static void loadDefault();

private:
	std::vector<UiMotionTrigger> m_triggers;
	std::vector<UiMotionBinding> m_bindings;
};

bool uiMotionPathMatches(std::string_view pattern, std::string_view path);
