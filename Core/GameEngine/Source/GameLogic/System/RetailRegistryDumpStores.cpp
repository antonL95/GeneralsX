#include "PreRTS.h"
#include "Common/RetailRegistryDump.h"

#include "Common/AsciiString.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/CrateSystem.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/Weapon.h"
#include "Lib/RGBColor.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace RetailRegistryDump
{
namespace
{
template <class T>
T load(const unsigned char* field)
{
	T value;
	std::memcpy(&value, field, sizeof value);
	return value;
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

std::string decodeReal(const unsigned char* field, const void*) { return formatReal(load<float>(field)); }
std::string decodeBool(const unsigned char* field, const void*) { return load<unsigned char>(field) ? "1" : "0"; }
std::string decodeInt(const unsigned char* field, const void*) { return std::to_string(load<int>(field)); }
std::string decodeUInt(const unsigned char* field, const void*) { return std::to_string(load<unsigned int>(field)); }
std::string decodeU16(const unsigned char* field, const void*) { return std::to_string(load<unsigned short>(field)); }
std::string decodeU8(const unsigned char* field, const void*) { return std::to_string(load<unsigned char>(field)); }
std::string decodeI8(const unsigned char* field, const void*) { return std::to_string(static_cast<int>(load<signed char>(field))); }
std::string decodeAscii(const unsigned char* field, const void*) { return reinterpret_cast<const AsciiString*>(field)->str(); }

std::string decodeCoord3D(const unsigned char* field, const void*)
{
	const Coord3D value = load<Coord3D>(field);
	return formatReal(value.x) + "," + formatReal(value.y) + "," + formatReal(value.z);
}

std::string decodeCoord2D(const unsigned char* field, const void*)
{
	const Coord2D value = load<Coord2D>(field);
	return formatReal(value.x) + "," + formatReal(value.y);
}

std::string decodeICoord2D(const unsigned char* field, const void*)
{
	const ICoord2D value = load<ICoord2D>(field);
	return std::to_string(value.x) + "," + std::to_string(value.y);
}

std::string decodeRGB(const unsigned char* field, const void*)
{
	const RGBColor value = load<RGBColor>(field);
	return formatReal(value.red) + "," + formatReal(value.green) + "," + formatReal(value.blue);
}

std::string decodeBits32(const unsigned char* field, const void*)
{
	const unsigned int bits = load<unsigned int>(field);
	std::string text;
	for (int bit = 0; bit < 32; ++bit)
	{
		if (!(bits & (1u << bit)))
			continue;
		if (!text.empty())
			text += ',';
		text += std::to_string(bit);
	}
	return text;
}

std::string decodeAsciiVector(const unsigned char* field, const void*)
{
	const std::vector<AsciiString>& names = *reinterpret_cast<const std::vector<AsciiString>*>(field);
	std::string text;
	for (const AsciiString& name : names)
	{
		if (!text.empty())
			text += ';';
		text += name.str();
	}
	return text;
}

std::string decodeScienceVector(const unsigned char* field, const void*)
{
	const std::vector<ScienceType>& sciences = *reinterpret_cast<const std::vector<ScienceType>*>(field);
	std::string text;
	for (ScienceType science : sciences)
	{
		if (!text.empty())
			text += ';';
		text += TheScienceStore->getInternalNameForScience(science).str();
	}
	return text;
}

std::string decodeScience(const unsigned char* field, const void*)
{
	const ScienceType science = load<ScienceType>(field);
	return science == SCIENCE_INVALID ? "<null>" : std::string(TheScienceStore->getInternalNameForScience(science).str());
}

std::string decodeWeaponRef(const unsigned char* field, const void*)
{
	const WeaponTemplate* target = load<const WeaponTemplate*>(field);
	return target ? std::string(target->getName().str()) : "<null>";
}

std::string decodeUpgradeRef(const unsigned char* field, const void*)
{
	const UpgradeTemplate* target = load<const UpgradeTemplate*>(field);
	return target ? std::string(target->getUpgradeName().str()) : "<null>";
}

std::string decodeSpecialPowerRef(const unsigned char* field, const void*)
{
	const SpecialPowerTemplate* target = load<const SpecialPowerTemplate*>(field);
	return target ? std::string(target->getName().str()) : "<null>";
}

const void* proc(INIFieldParseProc parse)
{
	return reinterpret_cast<const void*>(parse);
}

const std::vector<ParserInfo>& parsers()
{
	static const std::vector<ParserInfo> table = {
		{ proc(INI::parseReal), "real", decodeReal, false },
		{ proc(INI::parsePositiveNonZeroReal), "real", decodeReal, false },
		{ proc(INI::parseBool), "bool", decodeBool, false },
		{ proc(INI::parseAsciiString), "astr", decodeAscii, false },
		{ proc(INI::parseQuotedAsciiString), "astr", decodeAscii, false },
		{ proc(INI::parseInt), "int", decodeInt, false },
		{ proc(INI::parseUnsignedInt), "uint", decodeUInt, false },
		{ proc(INI::parseUnsignedShort), "uint", decodeU16, false },
		{ proc(INI::parseUnsignedByte), "u8", decodeU8, false },
		{ proc(INI::parseDurationUnsignedInt), "frames_from_ms", decodeUInt, false },
		{ proc(INI::parseDurationReal), "frames_from_ms", decodeReal, false },
		{ proc(INI::parsePercentToReal), "percent", decodeReal, false },
		{ proc(INI::parseAngleReal), "angle", decodeReal, false },
		{ proc(INI::parseAngularVelocityReal), "angle", decodeReal, false },
		{ proc(INI::parseVelocityReal), "speed_per_frame", decodeReal, false },
		{ proc(INI::parseWeaponTemplate), "name_ref:Weapon", decodeWeaponRef, false },
		{ proc(INI::parseUpgradeTemplate), "name_ref:Upgrade", decodeUpgradeRef, false },
		{ proc(INI::parseSpecialPowerTemplate), "name_ref:SpecialPower", decodeSpecialPowerRef, false },
		{ proc(INI::parseScience), "name_ref:Science", decodeScience, false },
		{ proc(INI::parseCoord3D), "inline_struct:coord3d", decodeCoord3D, false },
		{ proc(INI::parseCoord2D), "inline_struct:coord2d", decodeCoord2D, false },
		{ proc(INI::parseICoord2D), "inline_struct:icoord2d", decodeICoord2D, false },
		{ proc(INI::parseRGBColor), "inline_struct:rgb_color", decodeRGB, false },
		{ proc(INI::parseAsciiStringVector), "list_of:astr", decodeAsciiVector, false },
		{ proc(INI::parseAsciiStringVectorAppend), "list_of:astr", decodeAsciiVector, false },
		{ proc(INI::parseScienceVector), "list_of:astr", decodeScienceVector, false },
		{ proc(INI::parseIndexList), "indexlist:user", decodeInt, false },
		{ proc(INI::parseByteSizedIndexList), "indexlist:user", decodeI8, false },
		{ proc(INI::parseBitString32), "bitflags:user", decodeBits32, false },
		{ proc(INI::parseLookupList), "enum:user", decodeInt, false },
	};
	return table;
}

typedef TableAt<FieldParse> Table;

std::vector<Table> singleTable(const FieldParse* table)
{
	return { { table, 0 } };
}

void dumpModules(Writer& writer, const std::string& store, const std::string& entry, const std::string& prefix, const ModuleInfo& modules, std::size_t& found, std::map<std::string, std::size_t>& missing)
{
	const Int count = modules.getCount();
	for (Int i = 0; i < count; ++i)
	{
		const std::string tag = modules.getNthTag(i).str();
		const std::string path = prefix + "module:" + (tag.empty() ? std::string(modules.getNthName(i).str()) : tag);
		writer.row(store, entry, path, "", "astr", modules.getNthName(i).str(), "");
		const ModuleData* data = modules.getNthData(i);
		const BuildMultiIniFieldProc build = reinterpret_cast<BuildMultiIniFieldProc>(const_cast<void*>(moduleFieldProc(data)));
		if (!build)
		{
			++missing[modules.getNthName(i).str()];
			continue;
		}
		++found;
		MultiIniFieldParse multi;
		build(multi);
		std::vector<Table> chain;
		for (Int t = 0; t < multi.getCount(); ++t)
			chain.push_back({ multi.getNthFieldParse(t), multi.getNthExtraOffset(t) });
		writer.dumpChain(store, entry, path, chain, data, 0);
	}
}

void dumpObjects(Writer& writer)
{
	std::vector<const ThingTemplate*> templates;
	for (const ThingTemplate* t = TheThingFactory->firstTemplate(); t; t = t->friend_getNextTemplate())
		templates.push_back(t);
	std::sort(templates.begin(), templates.end(), [](const ThingTemplate* a, const ThingTemplate* b) {
		return std::strcmp(a->getName().str(), b->getName().str()) < 0;
	});
	std::size_t found = 0;
	std::map<std::string, std::size_t> missing;
	for (const ThingTemplate* head : templates)
	{
		const std::string name = head->getName().str();
		int index = -1;
		for (const ThingTemplate* t = head; t; t = static_cast<const ThingTemplate*>(t->getNextOverride()), ++index)
		{
			const std::string prefix = index < 0 ? std::string() : "override:" + std::to_string(index);
			writer.dumpChain("Object", name, prefix, singleTable(t->getFieldParse()), t, sizeof(ThingTemplate));
			const std::string modulePrefix = prefix.empty() ? prefix : prefix + "/";
			dumpModules(writer, "Object", name, modulePrefix, t->getBehaviorModuleInfo(), found, missing);
			dumpModules(writer, "Object", name, modulePrefix, t->getDrawModuleInfo(), found, missing);
			dumpModules(writer, "Object", name, modulePrefix, t->getClientUpdateModuleInfo(), found, missing);
		}
	}
	std::size_t missingTotal = 0;
	for (const auto& entry : missing)
	{
		missingTotal += entry.second;
		std::fprintf(stderr, "registry dump: module without a field table %s x%zu\n", entry.first.c_str(), entry.second);
	}
	std::fprintf(stderr, "registry dump: %zu templates, modules with a field table %zu, without %zu\n", templates.size(), found, missingTotal);
}

void dumpWeapons(Writer& writer)
{
	for (const WeaponTemplate* t : TheWeaponStore->getWeaponTemplates())
		writer.dumpChain("Weapon", t->getName().str(), "", singleTable(t->getFieldParse()), t, sizeof(WeaponTemplate));
}

void dumpUpgrades(Writer& writer)
{
	for (const UpgradeTemplate* t = TheUpgradeCenter->firstUpgradeTemplate(); t; t = t->friend_getNext())
		writer.dumpChain("Upgrade", t->getUpgradeName().str(), "", singleTable(t->getFieldParse()), t, sizeof(UpgradeTemplate));
}

void dumpLocomotors(Writer& writer)
{
	for (const auto& entry : TheLocomotorStore->getLocomotorTemplates())
	{
		const LocomotorTemplate* t = entry.second;
		writer.dumpChain("Locomotor", t->getName().str(), "", singleTable(t->getFieldParse()), t, sizeof(LocomotorTemplate));
	}
}

void dumpSpecialPowers(Writer& writer)
{
	const Int count = TheSpecialPowerStore->getNumSpecialPowers();
	for (Int i = 0; i < count; ++i)
	{
		const SpecialPowerTemplate* t = TheSpecialPowerStore->getSpecialPowerTemplateByIndex(i);
		writer.dumpChain("SpecialPower", t->getName().str(), "", singleTable(SpecialPowerTemplate::getFieldParse()), t, sizeof(SpecialPowerTemplate));
	}
}

void dumpCrates(Writer& writer)
{
	for (CrateTemplate* t : TheCrateSystem->getCrateTemplates())
		writer.dumpChain("CrateData", t->getName().str(), "", singleTable(t->getFieldParse()), t, sizeof(CrateTemplate));
}

void dumpCommands(Writer& writer)
{
	if (!TheRetailCommandCatalog)
		return;
	for (const CommandButton* t = TheRetailCommandCatalog->getCommandButtons(); t; t = t->getNext())
		writer.dumpChain("CommandButton", t->getName().str(), "", singleTable(t->getFieldParse()), t, sizeof(CommandButton));
	for (const CommandSet* t = TheRetailCommandCatalog->getCommandSets(); t; t = t->getNext())
		writer.dumpChain("CommandSet", t->getName().str(), "", singleTable(t->friend_getFieldParse()), t, sizeof(CommandSet));
}

void dumpPlayerTemplates(Writer& writer)
{
	const Int count = ThePlayerTemplateStore->getPlayerTemplateCount();
	for (Int i = 0; i < count; ++i)
	{
		const PlayerTemplate* t = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		writer.dumpChain("PlayerTemplate", t->getName().str(), "", singleTable(PlayerTemplate::getFieldParse()), t, sizeof(PlayerTemplate));
	}
}

void dumpSingletons(Writer& writer)
{
	writer.dumpChain("GameData", "GameData", "", singleTable(GlobalData::getFieldParseTable()), TheWritableGlobalData, sizeof(GlobalData));
	writer.dumpChain("MultiplayerSettings", "MultiplayerSettings", "", singleTable(TheMultiplayerSettings->getFieldParse()), TheMultiplayerSettings, 0);
}
}

void writeRegistryDump(const char* path)
{
	std::FILE* out = std::fopen(path, "wb");
	if (!out)
	{
		std::fprintf(stderr, "registry dump: cannot open %s\n", path);
		return;
	}
	const std::vector<ParserInfo>& table = parsers();
	Writer writer(out, table.data(), table.size());
	writer.writeHeader();
	dumpObjects(writer);
	dumpWeapons(writer);
	dumpUpgrades(writer);
	dumpLocomotors(writer);
	dumpSpecialPowers(writer);
	dumpCrates(writer);
	dumpCommands(writer);
	dumpPlayerTemplates(writer);
	dumpSingletons(writer);
	std::fclose(out);
	std::fprintf(stderr, "registry dump: %zu rows to %s\n", writer.rows(), path);
}
}
