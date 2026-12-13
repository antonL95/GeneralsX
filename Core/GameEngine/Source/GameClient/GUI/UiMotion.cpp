#include "GameClient/UiMotion.h"

#include <cctype>
#include <charconv>
#include <sstream>

namespace
{
	std::vector<std::string> tokens(std::string_view line)
	{
		std::vector<std::string> out;
		std::istringstream stream{std::string(line)};
		std::string token;
		while (stream >> token)
			out.push_back(token);
		return out;
	}

	bool splitElement(std::string_view element, std::string &movie, std::string &path)
	{
		const size_t colon = element.find(':');
		if (colon == std::string_view::npos || colon == 0 || colon + 1 >= element.size())
			return false;
		movie = std::string(element.substr(0, colon));
		path = std::string(element.substr(colon + 1));
		return true;
	}

	bool segmentMatches(std::string_view pattern, std::string_view segment)
	{
		const size_t hash = pattern.find('#');
		if (hash == std::string_view::npos)
			return pattern == segment;
		const std::string_view head = pattern.substr(0, hash);
		const std::string_view tail = pattern.substr(hash + 1);
		if (segment.size() <= head.size() + tail.size() || segment.substr(0, head.size()) != head)
			return false;
		if (segment.substr(segment.size() - tail.size()) != tail)
			return false;
		const std::string_view digits = segment.substr(head.size(), segment.size() - head.size() - tail.size());
		for (char c : digits)
			if (!std::isdigit(static_cast<unsigned char>(c)))
				return false;
		return !digits.empty();
	}

	std::vector<std::string_view> splitSlash(std::string_view path)
	{
		std::vector<std::string_view> parts;
		size_t start = 0;
		while (start <= path.size())
		{
			const size_t end = path.find('/', start);
			parts.push_back(path.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start));
			if (end == std::string_view::npos)
				break;
			start = end + 1;
		}
		return parts;
	}
}

std::optional<UiMotionEvent> uiMotionEventFromName(std::string_view name)
{
	static const std::pair<const char *, UiMotionEvent> names[] = {
		{"Enter", UiMotionEvent::Enter}, {"Leave", UiMotionEvent::Leave}, {"Press", UiMotionEvent::Press},
		{"Release", UiMotionEvent::Release}, {"Disable", UiMotionEvent::Disable}, {"Enable", UiMotionEvent::Enable},
		{"Show", UiMotionEvent::Show}, {"Hide", UiMotionEvent::Hide}, {"Open", UiMotionEvent::Open},
		{"Close", UiMotionEvent::Close}, {"State", UiMotionEvent::State},
	};
	for (const auto &[text, event] : names)
		if (name == text)
			return event;
	return std::nullopt;
}

bool uiMotionPathMatches(std::string_view pattern, std::string_view path)
{
	const std::vector<std::string_view> left = splitSlash(pattern);
	const std::vector<std::string_view> right = splitSlash(path);
	if (left.size() != right.size())
		return false;
	for (size_t i = 0; i < left.size(); ++i)
		if (!segmentMatches(left[i], right[i]))
			return false;
	return true;
}

UiMotion &UiMotion::instance()
{
	static UiMotion motion;
	return motion;
}

void UiMotion::clear()
{
	m_triggers.clear();
	m_bindings.clear();
}

bool UiMotion::parse(std::string_view text, std::string &error)
{
	std::string screen;
	bool inside = false;
	size_t lineNumber = 0;
	std::vector<UiMotionTrigger> triggers;
	std::vector<UiMotionBinding> bindings;
	std::istringstream stream{std::string(text)};
	std::string raw;
	auto fail = [&](const std::string &message) {
		error = "line " + std::to_string(lineNumber) + ": " + message;
		return false;
	};
	while (std::getline(stream, raw))
	{
		++lineNumber;
		const std::vector<std::string> words = tokens(raw);
		if (words.empty())
			continue;
		if (words[0] == "UiMotion")
		{
			if (inside || words.size() != 2)
				return fail("bad UiMotion header");
			screen = words[1];
			inside = true;
			continue;
		}
		if (words[0] == "End")
		{
			if (!inside)
				return fail("End outside a block");
			inside = false;
			continue;
		}
		if (!inside)
			return fail("line outside a block");
		if (words.size() < 6 || words[1] != "=")
			return fail("malformed line");
		if (words[0] == "Element")
		{
			if (words.size() != 9 || words[2].empty() || words[3] != "Event" || words[4] != "=" || words[6] != "Label" || words[7] != "=")
				return fail("malformed Element line");
			UiMotionTrigger trigger;
			trigger.screen = screen;
			if (!splitElement(words[2], trigger.movie, trigger.path))
				return fail("Element needs movie:path");
			const auto event = uiMotionEventFromName(words[5]);
			if (!event)
				return fail("unknown event " + words[5]);
			trigger.event = *event;
			trigger.label = words[8];
			triggers.push_back(trigger);
		}
		else if (words[0] == "Handler")
		{
			if (words[3] != "Name" || words[4] != "=")
				return fail("malformed Handler line");
			UiMotionBinding binding;
			binding.screen = screen;
			const std::string &target = words[2];
			const size_t last = target.rfind(':');
			if (last == std::string::npos)
				return fail("Handler needs movie:path:frame");
			Int frame = 0;
			const char *begin = target.data() + last + 1;
			if (std::from_chars(begin, target.data() + target.size(), frame).ec != std::errc())
				return fail("Handler frame is not a number");
			if (!splitElement(std::string_view(target).substr(0, last), binding.movie, binding.path))
				return fail("Handler needs movie:path:frame");
			binding.frame = frame;
			binding.handler = words[5];
			if (words.size() > 6)
			{
				if (words[6] != "Args" || words[7] != "=")
					return fail("malformed Handler Args");
				binding.args.assign(words.begin() + 8, words.end());
			}
			bindings.push_back(binding);
		}
		else
			return fail("unknown key " + words[0]);
	}
	if (inside)
		return fail("block not closed");
	m_triggers.insert(m_triggers.end(), triggers.begin(), triggers.end());
	m_bindings.insert(m_bindings.end(), bindings.begin(), bindings.end());
	return true;
}

const UiMotionTrigger *UiMotion::find(std::string_view screen, std::string_view element, UiMotionEvent event)
{
	const size_t colon = element.find(':');
	if (colon == std::string_view::npos)
		return nullptr;
	const std::string_view movie = element.substr(0, colon);
	const std::string_view path = element.substr(colon + 1);
	const UiMotion &motion = instance();
	for (auto it = motion.m_triggers.rbegin(); it != motion.m_triggers.rend(); ++it)
		if (it->screen == screen && it->event == event && it->movie == movie && uiMotionPathMatches(it->path, path))
			return &*it;
	return nullptr;
}

const UiMotionBinding *UiMotion::findBinding(std::string_view movie, std::string_view path, Int frame)
{
	if (path.empty())
		path = ".";
	const UiMotion &motion = instance();
	for (auto it = motion.m_bindings.rbegin(); it != motion.m_bindings.rend(); ++it)
		if (it->movie == movie && it->frame == frame && uiMotionPathMatches(it->path, path))
			return &*it;
	return nullptr;
}
