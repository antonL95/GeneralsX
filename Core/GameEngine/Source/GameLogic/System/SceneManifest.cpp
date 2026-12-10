#include "GameLogic/SceneManifest.h"

#include <charconv>
#include <istream>

namespace
{
constexpr std::size_t FIELD_COUNT = 10;

std::vector<std::string> splitTabs(const std::string& line)
{
	std::vector<std::string> fields;
	std::size_t start = 0;
	while (start <= line.size())
	{
		std::size_t tab = line.find('\t', start);
		if (tab == std::string::npos)
			tab = line.size();
		fields.push_back(line.substr(start, tab - start));
		start = tab + 1;
	}
	return fields;
}

std::string text(const std::string& field)
{
	return field == "-" ? std::string() : field;
}

template <typename Number>
bool number(const std::string& field, Number& value)
{
	const char* end = field.data() + field.size();
	const auto parsed = std::from_chars(field.data(), end, value);
	return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool readEntry(const std::vector<std::string>& fields, SceneEntry& entry)
{
	if (fields.size() != FIELD_COUNT)
		return false;
	entry.id = text(fields[0]);
	entry.mapPath = text(fields[1]);
	entry.commandsPath = text(fields[2]);
	entry.setup = text(fields[3]);
	entry.rowsPath = text(fields[6]);
	entry.loadSave = text(fields[8]);
	if (entry.id.empty() || entry.mapPath.empty() || entry.commandsPath.empty())
		return false;
	return number(fields[4], entry.seed) && number(fields[5], entry.endFrame) &&
		(fields[7] == "-" || number(fields[7], entry.maxBuildFrames));
}
}

std::vector<SceneEntry> SceneManifest::parse(std::istream& input, std::string& error)
{
	std::vector<SceneEntry> scenes;
	std::string line;
	unsigned int lineNumber = 0;
	error.clear();
	while (std::getline(input, line))
	{
		++lineNumber;
		if (!line.empty() && line.back() == '\r')
			line.pop_back();
		if (line.empty())
			continue;
		SceneEntry entry;
		if (!readEntry(splitTabs(line), entry))
		{
			error = "manifest line " + std::to_string(lineNumber);
			return {};
		}
		scenes.push_back(std::move(entry));
	}
	return scenes;
}
