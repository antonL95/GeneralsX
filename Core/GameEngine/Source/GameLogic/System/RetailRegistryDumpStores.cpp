#define DEFINE_DEATH_NAMES
#define DEFINE_GEOMETRY_NAMES
#include "PreRTS.h"
#include "Common/RetailRegistryDump.h"

#include "Common/AsciiString.h"
#include "Common/AudioEventRTS.h"
#include "Common/DisabledTypes.h"
#include "Common/Geometry.h"
#include "Common/KindOf.h"
#include "Common/ModelState.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/GlobalData.h"
#include "Common/INI.h"
#include "Common/MultiplayerSettings.h"
#include "Common/PlayerTemplate.h"
#include "Common/Science.h"
#include "Common/SpecialPower.h"
#include "Common/SpecialPowerINI.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "GameClient/ControlBar.h"
#include "GameClient/FXList.h"
#include "GameClient/ParticleSys.h"
#include "GameLogic/ArmorSet.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Module/TransitionDamageFX.h"
#include "GameLogic/WeaponSetFlags.h"
#include "GameLogic/CrateSystem.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/Scripts.h"
#include "GameLogic/Weapon.h"
#include "Lib/RGBColor.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace RetailRegistryDump
{
DecodedField decodeWith(const void* parse, const unsigned char* field, const void* userData, const unsigned char* object);

namespace
{
template <class T>
T load(const unsigned char* field)
{
	T value;
	std::memcpy(&value, field, sizeof value);
	return value;
}

DecodedField decodeReal(const unsigned char* field, const void*, const unsigned char*) { return { formatReal(load<float>(field)) }; }
DecodedField decodeBool(const unsigned char* field, const void*, const unsigned char*) { return { load<unsigned char>(field) ? "1" : "0" }; }
DecodedField decodeInt(const unsigned char* field, const void*, const unsigned char*) { return { std::to_string(load<int>(field)) }; }
DecodedField decodeUInt(const unsigned char* field, const void*, const unsigned char*) { return { std::to_string(load<unsigned int>(field)) }; }
DecodedField decodeU16(const unsigned char* field, const void*, const unsigned char*) { return { std::to_string(load<unsigned short>(field)) }; }
DecodedField decodeU8(const unsigned char* field, const void*, const unsigned char*) { return { std::to_string(load<unsigned char>(field)) }; }
DecodedField decodeAscii(const unsigned char* field, const void*, const unsigned char*) { return { reinterpret_cast<const AsciiString*>(field)->str() }; }

DecodedField decodeCoord3D(const unsigned char* field, const void*, const unsigned char*)
{
	const Coord3D value = load<Coord3D>(field);
	return { formatReal(value.x) + "," + formatReal(value.y) + "," + formatReal(value.z) };
}

DecodedField decodeCoord2D(const unsigned char* field, const void*, const unsigned char*)
{
	const Coord2D value = load<Coord2D>(field);
	return { formatReal(value.x) + "," + formatReal(value.y) };
}

DecodedField decodeICoord2D(const unsigned char* field, const void*, const unsigned char*)
{
	const ICoord2D value = load<ICoord2D>(field);
	return { std::to_string(value.x) + "," + std::to_string(value.y) };
}

DecodedField decodeRGB(const unsigned char* field, const void*, const unsigned char*)
{
	const RGBColor value = load<RGBColor>(field);
	return { formatReal(value.red) + "," + formatReal(value.green) + "," + formatReal(value.blue) };
}

DecodedField decodeBits32(const unsigned char* field, const void*, const unsigned char*)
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
	return { std::move(text) };
}

DecodedField decodeAsciiVector(const unsigned char* field, const void*, const unsigned char*)
{
	const std::vector<AsciiString>& names = *reinterpret_cast<const std::vector<AsciiString>*>(field);
	std::string text;
	for (const AsciiString& name : names)
	{
		if (!text.empty())
			text += ';';
		text += name.str();
	}
	return { std::move(text) };
}

DecodedField decodeScienceVector(const unsigned char* field, const void*, const unsigned char*)
{
	const std::vector<ScienceType>& sciences = *reinterpret_cast<const std::vector<ScienceType>*>(field);
	std::string text;
	for (ScienceType science : sciences)
	{
		if (!TheScienceStore)
			break;
		if (!text.empty())
			text += ';';
		text += TheScienceStore->getInternalNameForScience(science).str();
	}
	return { std::move(text) };
}

DecodedField decodePrerequisites(const unsigned char* field, const void*, const unsigned char*)
{
	const ThingTemplate& object = *reinterpret_cast<const ThingTemplate*>(field);
	std::vector<PrerequisiteValues> prerequisites(object.getPrereqCount());
	for (Int i = 0; i < object.getPrereqCount(); ++i)
	{
		const ProductionPrerequisite& source = *object.getNthPrereq(i);
		for (Int unit = 0; unit < source.getUnitCount(); ++unit)
		{
			prerequisites[i].units.push_back(source.getUnitName(unit).str());
			prerequisites[i].unitOrWithPrevious.push_back(source.isUnitOrWithPrevious(unit));
		}
		if (!TheScienceStore)
			continue;
		for (ScienceType science : source.getSciences())
			prerequisites[i].sciences.push_back(TheScienceStore->getInternalNameForScience(science).str());
	}
	return { prerequisiteText(prerequisites) };
}

DecodedField decodeScience(const unsigned char* field, const void*, const unsigned char*)
{
	const ScienceType science = load<ScienceType>(field);
	if (!TheScienceStore)
		return { "<null>" };
	return { science == SCIENCE_INVALID ? "<null>" : TheScienceStore->getInternalNameForScience(science).str() };
}

DecodedField decodeWeaponRef(const unsigned char* field, const void*, const unsigned char*)
{
	const WeaponTemplate* target = load<const WeaponTemplate*>(field);
	return { target ? target->getName().str() : "<null>" };
}

DecodedField decodeUpgradeRef(const unsigned char* field, const void*, const unsigned char*)
{
	const UpgradeTemplate* target = load<const UpgradeTemplate*>(field);
	return { target ? target->getUpgradeName().str() : "<null>" };
}

DecodedField decodeSpecialPowerRef(const unsigned char* field, const void*, const unsigned char*)
{
	const SpecialPowerTemplate* target = load<const SpecialPowerTemplate*>(field);
	return { target ? target->getName().str() : "<null>" };
}

const void* proc(INIFieldParseProc parse)
{
	return reinterpret_cast<const void*>(parse);
}

template <std::size_t N, class Tag>
DecodedField decodeFlags(const unsigned char* field, const void*, const unsigned char*)
{
	const BitFlags<N, Tag>& flags = *reinterpret_cast<const BitFlags<N, Tag>*>(field);
	return { flagText(flags, BitFlags<N, Tag>::getBitNames(), N) };
}

template <std::size_t N, class Tag>
ParserInfo flagParser(BitFlags<N, Tag>*)
{
	return { proc(&BitFlags<N, Tag>::parseFromINI), "bitflags:engine", decodeFlags<N, Tag>, false };
}

template <class Flags>
DecodedField decodeSingleFlag(const unsigned char* field, const void*, const unsigned char*)
{
	const int index = load<int>(field);
	const char* const* names = Flags::getBitNames();
	for (int i = 0; names[i]; ++i)
		if (i == index)
			return { names[i] };
	return { "" };
}

const std::string& storeName(const void* pointer)
{
	static std::map<const void*, std::string> names;
	static bool collected = false;
	if (!collected)
	{
		collected = true;
		if (TheObjectCreationListStore)
			TheObjectCreationListStore->collectNames(names);
		if (TheFXListStore)
			TheFXListStore->collectNames(names);
	}
	static const std::string unknown = "<unnamed>";
	const auto found = names.find(pointer);
	return found == names.end() ? unknown : found->second;
}

template <class T>
std::string storedName(const T* target)
{
	return target ? storeName(target) : std::string("<null>");
}

std::string particleName(const ParticleSystemTemplate* target)
{
	return nameOrNull(target ? target->getName().str() : nullptr);
}

DecodedField decodeObjectCreationList(const unsigned char* field, const void*, const unsigned char*)
{
	return { storedName(load<const ObjectCreationList*>(field)) };
}

DecodedField decodeFXList(const unsigned char* field, const void*, const unsigned char*)
{
	return { storedName(load<const FXList*>(field)) };
}

DecodedField decodeParticleSystem(const unsigned char* field, const void*, const unsigned char*)
{
	return { particleName(load<const ParticleSystemTemplate*>(field)) };
}

DecodedField decodeDynamicAudio(const unsigned char* field, const void*, const unsigned char*)
{
	const RefCountPtr<DynamicAudioEventRTS>& audio = *reinterpret_cast<const RefCountPtr<DynamicAudioEventRTS>*>(field);
	return { soundText(audio ? audio->getEventName().str() : nullptr) };
}

DecodedField decodeAudio(const unsigned char* field, const void*, const unsigned char*)
{
	return { reinterpret_cast<const AudioEventRTS*>(field)->getEventName().str() };
}

DecodedField decodeDeathTypes(const unsigned char* field, const void*, const unsigned char*)
{
	const DeathTypeFlags flags = load<DeathTypeFlags>(field);
	std::vector<std::string> names;
	for (Int death = 0; death < 32 && TheDeathNames[death]; ++death)
		if (getDeathTypeFlag(flags, static_cast<DeathType>(death)))
			names.push_back(TheDeathNames[death]);
	return { listText(names, ' ') };
}

DecodedField decodeColorInt(const unsigned char* field, const void*, const unsigned char*) { return { std::to_string(load<int>(field)) }; }

DecodedField decodeGeometryType(const unsigned char* field, const void*, const unsigned char*)
{
	const GeometryInfo& geometry = *reinterpret_cast<const GeometryInfo*>(field);
	return { GeometryNames[geometry.getGeomType()] };
}

DecodedField decodeGeometrySmall(const unsigned char* field, const void*, const unsigned char*)
{
	return { reinterpret_cast<const GeometryInfo*>(field)->getIsSmall() ? "1" : "0" };
}

DecodedField decodeGeometryHeight(const unsigned char* field, const void*, const unsigned char*)
{
	return { formatReal(reinterpret_cast<const GeometryInfo*>(field)->getRawHeight()) };
}

DecodedField decodeGeometryMajor(const unsigned char* field, const void*, const unsigned char*)
{
	return { formatReal(reinterpret_cast<const GeometryInfo*>(field)->getMajorRadius()) };
}

DecodedField decodeGeometryMinor(const unsigned char* field, const void*, const unsigned char*)
{
	return { formatReal(reinterpret_cast<const GeometryInfo*>(field)->getMinorRadius()) };
}

DecodedField decodeAnimation(const unsigned char* field, const void*, const unsigned char*)
{
	const SpecialPowerAnimation& animation = stored<SpecialPowerAnimation>(field);
	const char* state = animation.m_condition < 0 ? nullptr : ModelConditionFlags::getBitNames()[animation.m_condition];
	return { animationText(state, animation.m_duration, animation.m_triggerTime) };
}

DecodedField decodeFilter(const unsigned char* field, const void*, const unsigned char*)
{
	static constexpr const char* rules[] =
	{
		"SELF", "ALLIES", "ENEMIES", "NEUTRALS", "SUICIDE", "NOT_SIMILAR", "NOT_AIRBORNE",
		"PROJECTILES", "SAME_HEIGHT_ONLY", "MINES", "ALL", "ANY", "NONE", "SAME_PLAYER"
	};
	const SpecialPowerObjectFilter& filter = stored<SpecialPowerObjectFilter>(field);
	FilterValues values;
	for (std::size_t i = 0; i < std::size(rules); ++i)
		if (filter.m_rules & (1u << i))
			values.rules.push_back(rules[i]);
	for (Int i = 0; i < KINDOF_COUNT; ++i)
	{
		if (filter.m_includeKinds.test(i))
			values.included.push_back(KindOfMaskType::getBitNames()[i]);
		if (filter.m_excludeKinds.test(i))
			values.excluded.push_back(KindOfMaskType::getBitNames()[i]);
	}
	for (const AsciiString& name : filter.m_includeObjects)
		values.included.push_back(name.str());
	for (const AsciiString& name : filter.m_excludeObjects)
		values.excluded.push_back(name.str());
	return { filterText(values) };
}

const std::vector<ParserInfo>& parsers()
{
	static const std::vector<ParserInfo> builtIn = {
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
		{ proc(ThingTemplate::prerequisitesParseProc()), "inline_struct:prerequisites", decodePrerequisites, false },
		{ proc(INI::parseCoord3D), "inline_struct:coord3d", decodeCoord3D, false },
		{ proc(INI::parseCoord2D), "inline_struct:coord2d", decodeCoord2D, false },
		{ proc(INI::parseICoord2D), "inline_struct:icoord2d", decodeICoord2D, false },
		{ proc(INI::parseRGBColor), "inline_struct:rgb_color", decodeRGB, false },
		{ proc(INI::parseAsciiStringVector), "list_of:astr", decodeAsciiVector, false },
		{ proc(INI::parseAsciiStringVectorAppend), "list_of:astr", decodeAsciiVector, false },
		{ proc(INI::parseScienceVector), "list_of:astr", decodeScienceVector, false },
		{ proc(INI::parseIndexList), "indexlist:user", decodeIndexList, false },
		{ proc(INI::parseByteSizedIndexList), "indexlist8:user", decodeByteIndexList, false },
		{ proc(INI::parseBitString32), "bitflags:user", decodeBits32, false },
		{ proc(INI::parseLookupList), "enum:user", decodeLookupList<LookupListRec>, false },
		{ proc(INI::parseObjectCreationList), "name_ref:ObjectCreationList", decodeObjectCreationList, false },
		{ proc(INI::parseFXList), "name_ref:FXList", decodeFXList, false },
		{ proc(INI::parseParticleSystemTemplate), "name_ref:FXParticleSystem", decodeParticleSystem, false },
		{ proc(INI::parseDynamicAudioEventRTS), "astr:audio", decodeDynamicAudio, false },
		{ proc(INI::parseAudioEventRTS), "astr:audio", decodeAudio, false },
		{ proc(INI::parseDeathTypeFlags), "bitflags:DeathType", decodeDeathTypes, false },
		{ proc(INI::parseDamageTypeFlags), "bitflags:DamageType", decodeFlags<DAMAGE_NUM_TYPES, DamageTypeFlagsTag>, false },
		{ proc(INI::parseBitInInt32), "bitflags:user", decodeBits32, false },
		{ proc(INI::parseEngineDurationUnsignedInt), "uint", decodeUInt, false },
		{ proc(INI::parseAccelerationReal), "real", decodeReal, false },
		{ proc(INI::parseColorInt), "int", decodeColorInt, false },
		{ proc(parseSpecialPowerModelCondition), "enum:ModelCondition", decodeSingleFlag<ModelConditionFlags>, false },
		{ proc(SpecialPowerAnimation::parse), "custom:anim_and_duration", decodeAnimation, false },
		{ proc(SpecialPowerObjectFilter::parse), "inline_struct:object_filter", decodeFilter, false },
		{ proc(TransitionDamageFXModuleData::parseFXList), "name_ref:FXList", decodeFXList, false },
		{ proc(TransitionDamageFXModuleData::parseObjectCreationList), "name_ref:ObjectCreationList", decodeObjectCreationList, false },
		{ proc(TransitionDamageFXModuleData::parseParticleSystem), "name_ref:FXParticleSystem", decodeParticleSystem, false },
		flagParser(static_cast<ObjectStatusMaskType*>(nullptr)),
		flagParser(static_cast<KindOfMaskType*>(nullptr)),
		flagParser(static_cast<ModelConditionFlags*>(nullptr)),
		flagParser(static_cast<WeaponSetFlags*>(nullptr)),
		{ proc(&DisabledMaskType::parseFromINI), "bitflags:DisabledType", decodeFlags<DISABLED_COUNT, DisabledMaskTypeTag>, false },
		{ proc(&DamageTypeFlags::parseSingleBitFromINI), "enum:engine", decodeSingleFlag<DamageTypeFlags>, false },
		{ proc(&ObjectStatusMaskType::parseSingleBitFromINI), "enum:engine", decodeSingleFlag<ObjectStatusMaskType>, false },
		{ proc(&ModelConditionFlags::parseSingleBitFromINI), "enum:engine", decodeSingleFlag<ModelConditionFlags>, false },
		{ proc(&ArmorSetFlags::parseSingleBitFromINI), "enum:engine", decodeSingleFlag<ArmorSetFlags>, false },
		{ proc(GeometryInfo::parseGeometryType), "enum:GeometryType", decodeGeometryType, false },
		{ proc(GeometryInfo::parseGeometryIsSmall), "bool", decodeGeometrySmall, false },
		{ proc(GeometryInfo::parseGeometryHeight), "real", decodeGeometryHeight, false },
		{ proc(GeometryInfo::parseGeometryMajorRadius), "real", decodeGeometryMajor, false },
		{ proc(GeometryInfo::parseGeometryMinorRadius), "real", decodeGeometryMinor, false },
	};
	static const std::vector<ParserInfo> table = [] {
		ThingTemplate::registerDumpParsers();
		std::vector<ParserInfo> all = builtIn;
		all.insert(all.end(), registeredParsers().begin(), registeredParsers().end());
		return all;
	}();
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

void dumpLocomotorSets(Writer& writer, const std::string& entry, const std::string& prefix, const ThingTemplate& object)
{
	for (const ThingTemplate::RotWKLocomotorSet& set : object.getRotWKObjectData().locomotorSets)
	{
		if (set.setType < 0)
			continue;
		AsciiString condition = set.condition;
		condition.toUpper();
		writer.locomotorSet(entry, prefix, { condition.str(), set.locomotor.str(), set.speed });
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
			dumpLocomotorSets(writer, name, prefix, *t);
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
		if (t->getRotwkVariantBase())
			continue;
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

const char* const kCapturedStores[] = {
	"AIBase", "AIData", "Armor", "ArmyDefinition", "AudioSettings", "AutoResolveHandicapLevel", "AwardSystem", "BannerType",
	"Bridge", "CreateAHeroSystem", "CrowdResponse", "DamageFX", "DrawGroupInfo", "EmotionNugget", "ExperienceScalarTable",
	"FXList", "FactionVictoryData", "Fire", "FireLogicSystem", "FormationAssistant", "LinearCampaign", "LivingWorldAITemplate",
	"LivingWorldAutoResolveResourceBonus", "LivingWorldAutoResolveSciencePurchasePointBonus", "LivingWorldBuilding",
	"LivingWorldCampaign", "LivingWorldPlayerArmy", "LivingWorldPlayerTemplate", "LivingWorldRegionCampaign",
	"LivingWorldRegionEffects", "MiscEvaData", "ModifierList", "Mouse", "ObjectCreationList", "PlayerAIType", "Rank", "Road",
	"Science", "SkirmishAIData", "StanceTemplate", "Terrain", "VictorySystemData", "WaterTransparency", "Weather",
};

const char* const kUncapturedStores[] = {
	"AutoResolveArmor", "AutoResolveBody", "AutoResolveCombatChain", "AutoResolveLeadership", "AutoResolveWeapon",
};

CapturedBlocks& captured()
{
	static CapturedBlocks blocks;
	return blocks;
}

struct BlockState
{
	bool active = false;
	int depth = 0;
};

BlockState& blockState()
{
	static BlockState state;
	return state;
}

bool isCapturedStore(const char* keyword)
{
	for (const char* store : kCapturedStores)
		if (std::strcmp(store, keyword) == 0)
			return true;
	return false;
}

std::string entryOfLine(const char* keyword, const char* line)
{
	std::string text = line ? line : "";
	std::size_t at = 0;
	auto skipSeparators = [&]() { while (at < text.size() && (text[at] == ' ' || text[at] == '\t' || text[at] == '=')) ++at; };
	auto takeWord = [&]() {
		const std::size_t start = at;
		while (at < text.size() && text[at] != ' ' && text[at] != '\t' && text[at] != '=' && text[at] != '\r' && text[at] != '\n' && text[at] != ';')
			++at;
		return text.substr(start, at - start);
	};
	skipSeparators();
	takeWord();
	skipSeparators();
	const std::string name = takeWord();
	return name.empty() ? std::string(keyword) : name;
}

void dumpScriptTemplates(Writer& writer)
{
	if (!TheScriptEngine)
		return;
	for (Int i = 0; i < ScriptAction::NUM_ITEMS; ++i)
	{
		const ActionTemplate* t = TheScriptEngine->getActionTemplate(i);
		if (t && t->m_internalName.isNotEmpty())
			writer.scriptTemplate("ScriptAction", t->m_internalName.str(), t->m_uiName.str(), t->m_uiName2.str(), t->m_helpText.str());
	}
	for (Int i = 0; i < Condition::NUM_ITEMS; ++i)
	{
		const ConditionTemplate* t = TheScriptEngine->getConditionTemplate(i);
		if (t && t->m_internalName.isNotEmpty())
			writer.scriptTemplate("ScriptCondition", t->m_internalName.str(), t->m_uiName.str(), t->m_uiName2.str(), t->m_helpText.str());
	}
}

void dumpSingletons(Writer& writer)
{
	writer.dumpChain("GameData", "GameData", "", singleTable(GlobalData::getFieldParseTable()), TheWritableGlobalData, sizeof(GlobalData));
	writer.dumpChain("MultiplayerSettings", "MultiplayerSettings", "", singleTable(TheMultiplayerSettings->getFieldParse()), TheMultiplayerSettings, 0);
}
}

DecodedField decodeWith(const void* parse, const unsigned char* field, const void* userData, const unsigned char* object)
{
	for (const ParserInfo& parser : parsers())
		if (parser.proc == parse && parser.decode)
			return parser.decode(field, userData, object);
	return { "" };
}

void enterBlock(const char* keyword, const char* line)
{
	BlockState& state = blockState();
	state.active = false;
	state.depth = 0;
	if (!isRequested() || !keyword || !isCapturedStore(keyword))
		return;
	captured().begin(keyword, entryOfLine(keyword, line), std::strcmp(keyword, "AIBase") == 0);
	state.active = true;
}

void leaveBlock()
{
	blockState().active = false;
	blockState().depth = 0;
}

bool enterFields()
{
	BlockState& state = blockState();
	if (!state.active)
		return false;
	return state.depth++ == 0;
}

void leaveFields()
{
	BlockState& state = blockState();
	if (state.depth > 0)
		--state.depth;
}

void captureFields(const void* object, const MultiIniFieldParse& tables)
{
	std::vector<Table> chain;
	for (Int t = 0; t < tables.getCount(); ++t)
		chain.push_back({ tables.getNthFieldParse(t), tables.getNthExtraOffset(t) });
	const std::vector<ParserInfo>& table = parsers();
	captured().finish(table.data(), table.size(), chain, object, 0);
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
	ExperienceLevelStore::dumpRegistry(writer);
	dumpSpecialPowers(writer);
	dumpCrates(writer);
	dumpCommands(writer);
	dumpPlayerTemplates(writer);
	dumpSingletons(writer);
	dumpScriptTemplates(writer);
	const std::size_t capturedRows = captured().flush(out);
	std::vector<std::string> wanted;
	for (const char* store : kCapturedStores)
		wanted.push_back(store);
	for (const char* store : kUncapturedStores)
		wanted.push_back(store);
	const std::size_t missingRows = captured().flushMissing(out, wanted);
	std::fprintf(stderr, "registry dump: %zu captured block rows, %zu stores without rows\n", capturedRows, missingRows);
	std::fclose(out);
	std::fprintf(stderr, "registry dump: %zu rows to %s\n", writer.rows(), path);
}
}
