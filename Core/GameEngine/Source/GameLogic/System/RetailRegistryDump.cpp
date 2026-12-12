#include "Common/RetailRegistryDump.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unordered_map>

namespace RetailRegistryDump
{
namespace
{
std::unordered_map<const void*, const void*>& moduleProcs()
{
	static std::unordered_map<const void*, const void*> procs;
	return procs;
}

const std::size_t kMaxRawBytes = 256;
const std::size_t kUnknownTailBytes = 8;

DecodedField decodeIndex(int value, const void* userData)
{
	const auto names = static_cast<const char* const*>(userData);
	if (names && value >= 0)
		for (int index = 0; names[index]; ++index)
			if (index == value)
				return { names[index] };
	return unresolvedEnum(value);
}

std::string joined(const std::vector<std::string>& names, char separator)
{
	std::string text;
	for (const std::string& name : names)
	{
		if (!text.empty())
			text += separator;
		text += name;
	}
	return text;
}
}

std::string prerequisiteText(const std::vector<PrerequisiteValues>& prerequisites)
{
	std::string text;
	const auto add = [&text](const std::string& line) {
		if (!text.empty())
			text += ';';
		text += line;
	};
	for (const PrerequisiteValues& prerequisite : prerequisites)
	{
		std::string units;
		for (std::size_t i = 0; i < prerequisite.units.size(); ++i)
		{
			if (i)
				units += prerequisite.unitOrWithPrevious[i] ? '|' : '&';
			units += prerequisite.units[i];
		}
		if (!units.empty())
			add("Object:" + units);
		for (const std::string& science : prerequisite.sciences)
			add("Science:" + science);
	}
	return text;
}

std::string formatReal(double value)
{
	if (value == 0.0)
		return "0";
	const double rounded = std::round(value * 1e6) / 1e6;
	if (std::fabs(rounded - std::round(rounded)) < 1e-6)
		return std::to_string(static_cast<long long>(std::llround(rounded)));
	char buffer[64];
	std::snprintf(buffer, sizeof buffer, "%.6f", rounded);
	std::string text = buffer;
	while (!text.empty() && text.back() == '0')
		text.pop_back();
	if (!text.empty() && text.back() == '.')
		text.pop_back();
	return text;
}

DecodedField unresolvedEnum(int value)
{
	return { std::to_string(value), "unresolved_enum" };
}

DecodedField decodeIndexList(const unsigned char* field, const void* userData, const unsigned char*)
{
	int value;
	std::memcpy(&value, field, sizeof value);
	return decodeIndex(value, userData);
}

DecodedField decodeByteIndexList(const unsigned char* field, const void* userData, const unsigned char*)
{
	return decodeIndex(*field, userData);
}

std::string listText(const std::vector<std::string>& values, char separator)
{
	return joined(values, separator);
}

unsigned originalDeathBits(unsigned bits, int engineOnlyType)
{
	const unsigned dropped = static_cast<unsigned>(engineOnlyType - 1) & 31u;
	if (bits == ~0u)
		return bits;
	const unsigned below = bits & ((1u << dropped) - 1u);
	const unsigned above = static_cast<unsigned>((static_cast<unsigned long long>(bits) >> (dropped + 1u)) << dropped);
	return below | above;
}

std::string nameOrNull(const char* name)
{
	return name && *name ? name : "<null>";
}

std::string soundText(const char* name)
{
	return name && *name ? name : "NoSound";
}

std::string animationText(const char* state, unsigned duration, unsigned triggerTime)
{
	if (!state)
		return {};
	return std::string("AnimState:") + state + " AnimTime:" + std::to_string(duration) + " TriggerTime:" + std::to_string(triggerTime);
}

std::string rangeText(int low, int high)
{
	return std::to_string(low) + ".." + std::to_string(high);
}

std::string filterText(const FilterValues& filter)
{
	std::vector<std::string> tokens = filter.rules;
	for (const std::string& name : filter.included)
		tokens.push_back("+" + name);
	for (const std::string& name : filter.excluded)
		tokens.push_back("-" + name);
	return joined(tokens, ' ');
}

namespace
{
std::vector<ParserInfo>& registrations()
{
	static std::vector<ParserInfo> parsers;
	return parsers;
}
}

Registration::Registration(const void* proc, const char* kind, DecodeFn decode, bool skipped)
{
	registrations().push_back({ proc, kind, decode, skipped });
}

const std::vector<ParserInfo>& registeredParsers()
{
	return registrations();
}

const char* environmentVariable()
{
	return "GENERALSX_REGISTRY_DUMP";
}

bool isRequested()
{
	static const bool requested = std::getenv(environmentVariable()) != nullptr;
	return requested;
}

void noteModuleFieldProc(const void* data, const void* proc)
{
	if (isRequested())
		moduleProcs()[data] = proc;
}

const void* moduleFieldProc(const void* data)
{
	const auto found = moduleProcs().find(data);
	return found == moduleProcs().end() ? nullptr : found->second;
}

Writer::Writer(std::FILE* out, const ParserInfo* parsers, std::size_t parserCount)
	: m_out(out), m_sink(nullptr), m_parsers(parsers), m_parserCount(parserCount), m_rows(0)
{
}

Writer::Writer(std::string* sink, const ParserInfo* parsers, std::size_t parserCount)
	: m_out(nullptr), m_sink(sink), m_parsers(parsers), m_parserCount(parserCount), m_rows(0)
{
}

void Writer::writeHeader()
{
	std::fputs("store\tentry\tpath\tfield\tkind\tvalue\tsource\tmap\tflags\n", m_out);
}

std::string Writer::clean(const std::string& text)
{
	std::string result = text;
	for (char& c : result)
		if (c == '\t' || c == '\n' || c == '\r')
			c = ' ';
	return result;
}

void Writer::row(const std::string& store, const std::string& entry, const std::string& path, const std::string& field, const std::string& kind, const std::string& value, const std::string& flags)
{
	const std::string line = clean(store) + '\t' + clean(entry) + '\t' + clean(path) + '\t' + clean(field) + '\t' + clean(kind) + '\t' + clean(value) + "\tours\t\t" + clean(flags) + '\n';
	if (m_sink)
		*m_sink += line;
	else
		std::fwrite(line.data(), 1, line.size(), m_out);
	++m_rows;
}

void Writer::scriptTemplate(const std::string& store, const std::string& internalName, const std::string& uiName, const std::string& uiName2, const std::string& helpText)
{
	row(store, internalName, "", "InternalName", "astr", internalName, "");
	row(store, internalName, "", "UIName", "astr", uiName, "");
	row(store, internalName, "", "UIName2", "astr", uiName2, "");
	row(store, internalName, "", "HelpText", "astr", helpText, "");
}

void Writer::locomotorSet(const std::string& entry, const std::string& pathPrefix, const LocomotorSetValues& values)
{
	const std::string path = (pathPrefix.empty() ? std::string() : pathPrefix + ":") + "locomotor:" + values.set;
	row("Object", entry, path, "Locomotor", "astr", values.locomotor, "");
	row("Object", entry, path, "Speed", "real", formatReal(values.speed), "");
}

void Writer::experienceLevel(const ExperienceLevelValues& values)
{
	const std::string decal = "sub:SelectionDecal:0";
	const auto field = [this, &values](const std::string& path, const char* name, const char* kind, const std::string& value) {
		row("ExperienceLevel", values.name, path, name, kind, value, "");
	};
	const auto integer = [&field](const std::string& path, const char* name, const char* kind, int value) {
		field(path, name, kind, std::to_string(value));
	};
	const auto real = [&field](const std::string& path, const char* name, const char* kind, float value) {
		field(path, name, kind, formatReal(value));
	};
	const auto flag = [&integer](const char* name, bool value) {
		integer("", name, "bool", value ? 1 : 0);
	};
	integer("", "RequiredExperience", "int", values.requiredExperience);
	integer("", "ExperienceAward", "int", values.experienceAward);
	integer("", "ExperienceAwardOwnGuysDie", "int", values.experienceAwardOwnGuysDie);
	field("", "TargetNames", "list_of:astr", joined(values.targetNames, ';'));
	field("", "AttributeModifiers", "list_of:astr", joined(values.attributeModifiers, ';'));
	field("", "LevelUpOCL", "name_ref:ObjectCreationList", values.levelUpOcl.empty() ? "<null>" : values.levelUpOcl);
	if (!values.upgrades.empty())
		field("", "Upgrades", "inline_struct:experience_level", joined(values.upgrades, ' '));
	if (!values.levelUpFx.empty())
		field("", "LevelUpFx", "fx_list", values.levelUpFx);
	field("", "ModelConditionState", "bitflags:ModelCondition", joined(values.modelConditions, ' '));
	flag("ShowLevelUpTint", values.showLevelUpTint);
	field("", "LevelUpTintColor", "inline_struct:rgb_color", formatReal(values.tintColor[0]) + "," + formatReal(values.tintColor[1]) + "," + formatReal(values.tintColor[2]));
	integer("", "LevelUpTintPreColorTime", "int", values.tintPreColorTime);
	integer("", "LevelUpTintPostColorTime", "int", values.tintPostColorTime);
	integer("", "LevelUpTintSustainColorTime", "int", values.tintSustainColorTime);
	real("", "LevelUpTintFrequency", "real", values.tintFrequency);
	real("", "LevelUpTintAmplitude", "real", values.tintAmplitude);
	integer("", "Rank", "int", values.rank);
	flag("InformUpdateModule", values.informUpdateModule);
	field("", "EmotionType", "enum:EmotionType", values.emotionType.empty() ? "-1" : values.emotionType);
	flag("SinglePlayerOnly", values.singlePlayerOnly);
	flag("MultiPlayerOnly", values.multiPlayerOnly);
	field(decal, "Texture", "astr", values.decalTexture);
	field(decal, "Texture2", "astr", values.decalTexture2);
	field(decal, "Style", "bitflags:user", values.decalStyle);
	real(decal, "OpacityMin", "percent", values.decalOpacityMin);
	real(decal, "OpacityMax", "percent", values.decalOpacityMax);
	real(decal, "OpacityThrobTime", "real", values.decalOpacityThrobTime);
	real(decal, "MaxRadius", "real", values.decalMaxRadius);
	real(decal, "MinRadius", "real", values.decalMinRadius);
	integer(decal, "MaxSelectedUnits", "uint", values.decalMaxSelectedUnits);
	char color[11];
	std::snprintf(color, sizeof color, "0x%08X", values.decalColor);
	field(decal, "Color", "raw32", color);
	real(decal, "RotationsPerMinute", "real", values.decalRotationsPerMinute);
	real(decal, "SpiralAcceleration", "real", values.decalSpiralAcceleration);
	integer(decal, "OnlyVisibleToOwningPlayer", "bool", values.decalOnlyVisibleToOwningPlayer ? 1 : 0);
}

const ParserInfo* Writer::findParser(const void* proc) const
{
	for (std::size_t i = 0; i < m_parserCount; ++i)
		if (m_parsers[i].proc == proc)
			return &m_parsers[i];
	return nullptr;
}

void Writer::dumpSlots(const std::string& store, const std::string& entry, const std::string& path, const std::vector<Slot>& slots, const unsigned char* base, std::size_t objectSize)
{
	for (const Slot& slot : slots)
	{
		const ParserInfo* parser = findParser(slot.proc);
		if (parser && parser->skipped)
		{
			row(store, entry, path, slot.token, parser->kind, "", "skipped");
			continue;
		}
		if (parser && parser->decode)
		{
			const DecodedField decoded = parser->decode(base + slot.offset, slot.userData, base);
			row(store, entry, path, slot.token, parser->kind, decoded.value, decoded.flags);
			continue;
		}
		std::size_t length = objectSize > slot.offset ? objectSize - slot.offset : kUnknownTailBytes;
		for (const Slot& other : slots)
			if (other.offset > slot.offset)
				length = std::min(length, other.offset - slot.offset);
		length = std::min(length, kMaxRawBytes);
		static const char digits[] = "0123456789abcdef";
		std::string bytes = "bytes=";
		for (std::size_t i = 0; i < length; ++i)
		{
			bytes += digits[base[slot.offset + i] >> 4];
			bytes += digits[base[slot.offset + i] & 15];
		}
		row(store, entry, path, slot.token, "unmapped", bytes, "");
	}
}

void CapturedBlocks::begin(const std::string& store, const std::string& entry, bool append)
{
	m_current = std::make_pair(store, entry);
	if (!append)
		m_blocks[m_current] = Block();
	m_open = true;
}

std::size_t CapturedBlocks::flush(std::FILE* out) const
{
	std::size_t rows = 0;
	for (const auto& entry : m_blocks)
	{
		std::fwrite(entry.second.rows.data(), 1, entry.second.rows.size(), out);
		rows += entry.second.count;
	}
	return rows;
}

std::size_t CapturedBlocks::rowCount() const
{
	std::size_t rows = 0;
	for (const auto& entry : m_blocks)
		rows += entry.second.count;
	return rows;
}

std::size_t CapturedBlocks::flushMissing(std::FILE* out, const std::vector<std::string>& wanted) const
{
	std::size_t written = 0;
	for (const std::string& store : wanted)
	{
		bool present = false;
		for (const auto& entry : m_blocks)
			if (entry.first.first == store && entry.second.count > 0)
				present = true;
		if (present)
			continue;
		const std::string line = store + "\t\t\t\tmissing\t\tours\t\tmissing\n";
		std::fwrite(line.data(), 1, line.size(), out);
		++written;
	}
	return written;
}
}
