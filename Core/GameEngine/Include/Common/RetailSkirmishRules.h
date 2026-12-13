#pragma once

#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>

struct RetailSkirmishRules
{
	std::int32_t commandPointFactor = 0;
	bool ringHeroes = true;
	bool customHeroes = false;
};

inline bool isRetailGameModeActive(const RetailSkirmishRules& rules, std::string_view mode)
{
	constexpr std::string_view target = "ringheroes";
	if (mode.size() != target.size())
		return false;
	for (std::size_t i = 0; i < target.size(); ++i)
		if (std::tolower(static_cast<unsigned char>(mode[i])) != target[i])
			return false;
	return rules.ringHeroes;
}

inline std::string serializeRetailSkirmishRuleOptions(const RetailSkirmishRules& rules)
{
	if (rules.commandPointFactor > 0)
	{
		return "RF=" + std::to_string(rules.commandPointFactor) +
			";RR=" + (rules.ringHeroes ? "1" : "0") +
			";RH=" + (rules.customHeroes ? "1" : "0") + ";";
	}
	if (!rules.ringHeroes)
		return "RR=0;";
	return {};
}

inline bool applyRetailSkirmishRuleOption(RetailSkirmishRules& rules, std::string_view key, std::string_view value)
{
	if (key == "RF")
	{
		const std::string text(value);
		const long factor = std::strtol(text.c_str(), nullptr, 10);
		if (factor >= 1 && factor <= 10000)
			rules.commandPointFactor = static_cast<std::int32_t>(factor);
		return true;
	}
	if (key == "RR")
	{
		rules.ringHeroes = value == "1";
		return true;
	}
	if (key == "RH")
	{
		rules.customHeroes = value == "1";
		return true;
	}
	return false;
}
