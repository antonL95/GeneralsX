#include "PreRTS.h"

#include "GameLogic/CreateAHeroSystem.h"

#include <algorithm>
#include <limits>
#include <map>
#include <set>

#include "Common/FileSystem.h"
#include "Common/GameCommon.h"
#include "Common/INIAudit.h"
#include "Common/INI.h"
#include "Common/RetailINIStartup.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RetailFileLayers.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/Color.h"
#include "GameClient/ControlBar.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/Module/UnpauseSpecialPowerUpgrade.h"
#include "GameLogic/Object.h"
#include "GameNetwork/GameInfo.h"

namespace CreateAHeroSystem
{
namespace
{

struct SystemData
{
	Bool loaded = FALSE;
	AsciiString mapModeUpgradeName;
	AsciiString gameModeUpgradeName;
	AsciiString canBuildUpgradeName;
	AsciiString commandSetTemplate;
	AsciiString strategicDefeatStatName;
	AsciiString strategicVictoryStatName;
	AsciiString strategicMPDefeatStatName;
	AsciiString strategicMPVictoryStatName;
	AsciiString skirmishDefeatStatName;
	AsciiString skirmishVictoryStatName;
	AsciiString openPlayDefeatStatName;
	AsciiString openPlayVictoryStatName;
	AsciiString strategicCampaignVictoryStatName;
	AsciiString weaponGroupName;
	AsciiString selectedCheerAnimName;
	AsciiString examineWeaponAnimName;
	AsciiString examineSelfAnimName;
	Int examineAnimTweakValue = 0;
	Real specialAnimPercentChance = 0.0f;
	Int heroRevivalDiscount = 0;
	Int specialPowerDiscountPerLevel = 0;
	std::vector<CreateAHeroBlingDef> blings;
	std::vector<CreateAHeroBlingBinderDef> blingBinders;
	std::vector<CreateAHeroClassDef> classes;
};

SystemData s_data;
std::map<std::string, AsciiString> s_colorMasks;
constexpr Int emptyPowerIndex = 255;

const LookupListRec BlingTypeNames[] =
{
	{ "ATTRIBUTE", 0 },
	{ "APPEARANCE", 1 },
	{ nullptr, 0 }
};

void parsePercentInt(INI* ini, void*, void* store, const void*)
{
	const char* token = ini->getNextTokenOrNull();
	if (!token)
		return;
	Int* out = static_cast<Int*>(store);
	*out = std::atoi(token);
}

void parseAppendAsciiStringVector(INI* ini, void*, void* store, const void*)
{
	auto* vec = static_cast<std::vector<AsciiString>*>(store);
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		if (stricmp(token, "NONE") != 0)
			vec->emplace_back(token);
	}
}

void parseSubClassBlingUpgrades(INI* ini, void* instance, void*, const void*)
{
	auto* sub = static_cast<CreateAHeroSubClassDef*>(instance);
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		const CreateAHeroRules::ParsedBlingRef parsed = CreateAHeroRules::parseBlingToken(token);
		if (parsed.upgradeName.empty() || stricmp(parsed.upgradeName.c_str(), "NONE") == 0)
			continue;
		const AsciiString name(parsed.upgradeName.c_str());
		sub->blingUpgrades.push_back(name);
		if (parsed.isDefault)
			sub->defaultBlingUpgrades.push_back(name);
	}
}

void parseAttributeBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "GroupName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroAttributeDef, groupName) },
		{ "MinValueUpgrade", INI::parseAsciiString, nullptr, offsetof(CreateAHeroAttributeDef, minValueUpgrade) },
		{ "MaxValueUpgrade", INI::parseAsciiString, nullptr, offsetof(CreateAHeroAttributeDef, maxValueUpgrade) },
		{ "DefaultValueUpgrade", INI::parseAsciiString, nullptr, offsetof(CreateAHeroAttributeDef, defaultValueUpgrade) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroAttributeDef attr;
	ini->initFromINI(&attr, fields);
	static_cast<CreateAHeroSubClassDef*>(instance)->attributes.push_back(attr);
}

void parseViewInfoBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "FarPitch", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, farPitch) },
		{ "FarZoom", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, farZoom) },
		{ "FarFloor", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, farFloor) },
		{ "FarDist", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, farDist) },
		{ "FarShift", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, farShift) },
		{ "NearPitch", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, nearPitch) },
		{ "NearZoom", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, nearZoom) },
		{ "NearFloor", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, nearFloor) },
		{ "NearDist", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, nearDist) },
		{ "NearShift", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, nearShift) },
		{ "CloseUpPitch", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, closeUpPitch) },
		{ "CloseUpZoom", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, closeUpZoom) },
		{ "CloseUpFloor", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, closeUpFloor) },
		{ "CloseUpDist", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, closeUpDist) },
		{ "CloseUpShift", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, closeUpShift) },
		{ "PortraitPitch", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, portraitPitch) },
		{ "PortraitZoom", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, portraitZoom) },
		{ "PortraitFloor", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, portraitFloor) },
		{ "PortraitDist", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, portraitDist) },
		{ "PortraitShift", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, portraitShift) },
		{ "NormalCam", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, normalCam) },
		{ "CameraAngle", INI::parseReal, nullptr, offsetof(CreateAHeroViewInfoDef, cameraAngle) },
		{ "MapLocation", INI::parseInt, nullptr, offsetof(CreateAHeroViewInfoDef, mapLocation) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroViewInfoDef viewInfo;
	ini->initFromINI(&viewInfo, fields);
	static_cast<CreateAHeroSubClassDef*>(instance)->viewInfo = viewInfo;
}

void parseSubClassBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "NameTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, nameTag) },
		{ "DescriptionTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, descriptionTag) },
		{ "PowersDescTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, powersDescTag) },
		{ "UpgradeName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, upgradeName) },
		{ "IconImage", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, iconImage) },
		{ "ButtonImage", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, buttonImage) },
		{ "DefaultFaction", INI::parseAsciiString, nullptr, offsetof(CreateAHeroSubClassDef, defaultFaction) },
		{ "UsableFactions", parseAppendAsciiStringVector, nullptr, offsetof(CreateAHeroSubClassDef, usableFactions) },
		{ "SpendableAttributePoints", INI::parseInt, nullptr, offsetof(CreateAHeroSubClassDef, spendableAttributePoints) },
		{ "Awards", parseAppendAsciiStringVector, nullptr, offsetof(CreateAHeroSubClassDef, awards) },
		{ "Stats", parseAppendAsciiStringVector, nullptr, offsetof(CreateAHeroSubClassDef, stats) },
		{ "BlingUpgrades", parseSubClassBlingUpgrades, nullptr, 0 },
		{ "DefaultPrimaryColor", INI::parseRGBColor, nullptr, offsetof(CreateAHeroSubClassDef, defaultPrimaryColor) },
		{ "DefaultSecondaryColor", INI::parseRGBColor, nullptr, offsetof(CreateAHeroSubClassDef, defaultSecondaryColor) },
		{ "DefaultTertiaryColor", INI::parseRGBColor, nullptr, offsetof(CreateAHeroSubClassDef, defaultTertiaryColor) },
		{ "Attribute", parseAttributeBlock, nullptr, 0 },
		{ "ViewInfo", parseViewInfoBlock, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroSubClassDef sub;
	ini->initFromINI(&sub, fields);
	static_cast<CreateAHeroClassDef*>(instance)->subClasses.push_back(sub);
}

void parseBlingBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "NameTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingDef, nameTag) },
		{ "DescriptionTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingDef, descriptionTag) },
		{ "GroupName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingDef, groupName) },
		{ "BlingUpgradeName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingDef, blingUpgradeName) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroBlingDef bling;
	ini->initFromINI(&bling, fields);
	static_cast<SystemData*>(instance)->blings.push_back(bling);
}

void parseBlingBinderBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "GroupName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingBinderDef, groupName) },
		{ "DescriptionTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingBinderDef, descriptionTag) },
		{ "LabelTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroBlingBinderDef, labelTag) },
		{ "UISlot", INI::parseInt, nullptr, offsetof(CreateAHeroBlingBinderDef, uiSlot) },
		{ "BlingType", INI::parseLookupList, BlingTypeNames, offsetof(CreateAHeroBlingBinderDef, blingType) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroBlingBinderDef binder;
	ini->initFromINI(&binder, fields);
	static_cast<SystemData*>(instance)->blingBinders.push_back(binder);
}

void parseClassBlock(INI* ini, void* instance, void*, const void*)
{
	static const FieldParse fields[] =
	{
		{ "NameTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroClassDef, nameTag) },
		{ "DescriptionTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroClassDef, descriptionTag) },
		{ "PowersDescTag", INI::parseAsciiString, nullptr, offsetof(CreateAHeroClassDef, powersDescTag) },
		{ "UpgradeName", INI::parseAsciiString, nullptr, offsetof(CreateAHeroClassDef, upgradeName) },
		{ "IconImage", INI::parseAsciiString, nullptr, offsetof(CreateAHeroClassDef, iconImage) },
		{ "SubClass", parseSubClassBlock, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	CreateAHeroClassDef heroClass;
	ini->initFromINI(&heroClass, fields);
	static_cast<SystemData*>(instance)->classes.push_back(heroClass);
}

std::vector<AsciiString> groupUpgrades(const AsciiString& groupName)
{
	std::vector<AsciiString> out;
	for (const CreateAHeroBlingDef& b : s_data.blings)
	{
		if (b.groupName.compareNoCase(groupName) == 0)
			out.push_back(b.blingUpgradeName);
	}
	return out;
}

Int findUpgradeIndex(const std::vector<AsciiString>& list, const AsciiString& name)
{
	for (size_t i = 0; i < list.size(); ++i)
	{
		if (list[i].compareNoCase(name) == 0)
			return static_cast<Int>(i);
	}
	return -1;
}

std::vector<const CommandButton*> collectDesignerPowerButtons()
{
	std::vector<const CommandButton*> out;
	const CommandButton* head = TheRetailCommandCatalog
		? TheRetailCommandCatalog->getCommandButtons()
		: (TheControlBar ? TheControlBar->getCommandButtons() : nullptr);
	for (const CommandButton* btn = head; btn; btn = btn->getNext())
	{
		if (!btn->getCreateAHeroUIAllowableUpgrades().empty())
			out.push_back(btn);
	}
	std::sort(out.begin(), out.end(), [](const CommandButton* a, const CommandButton* b)
	{
		return a->getName().compareNoCase(b->getName()) < 0;
	});
	return out;
}

const CommandButton* findButtonByName(const AsciiString& name)
{
	if (TheRetailCommandCatalog)
		return TheRetailCommandCatalog->findCommandButton(name);
	if (TheControlBar)
		return TheControlBar->findCommandButton(name);
	return nullptr;
}

void grantNamedUpgrade(Object* hero, const AsciiString& upgradeName)
{
	if (!hero || !TheUpgradeCenter || upgradeName.isEmpty())
		return;
	const UpgradeTemplate* upgrade = TheUpgradeCenter->findUpgrade(upgradeName);
	if (!upgrade)
		return;
	if (upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER)
	{
		if (Player* player = hero->getControllingPlayer())
		{
			if (!player->hasUpgradeComplete(upgrade))
				player->addUpgrade(upgrade, UPGRADE_STATUS_COMPLETE);
		}
	}
	else if (!hero->hasUpgrade(upgrade))
	{
		hero->giveUpgrade(upgrade);
	}
}

bool isDesignUpgrade(const AsciiString& name)
{
	for (const auto &heroClass : s_data.classes)
	{
		if (heroClass.upgradeName == name)
			return true;
		for (const auto &type : heroClass.subClasses)
			if (type.upgradeName == name)
				return true;
	}
	return false;
}

void enableAuthoredPower(Object* hero, const SpecialPowerTemplate* power)
{
	if (!power)
		return;
	const NameKeyType unpauseKey = NAMEKEY("UnpauseSpecialPowerUpgrade");
	for (BehaviorModule** module = hero->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() != unpauseKey)
			continue;
		const auto* unpause = static_cast<const UnpauseSpecialPowerUpgrade*>(*module);
		const auto* data = unpause->getUnpauseData();
		if (data->m_specialPower != power)
			continue;
		if (unpause->isAlreadyUpgraded())
			return;
		const auto& triggers = data->m_upgradeMuxData;
#if !RTS_GENERALS
		const auto& names = triggers.m_activationUpgradeNames.empty() ? triggers.m_triggerUpgradeNames : triggers.m_activationUpgradeNames;
#else
		const auto& names = triggers.m_activationUpgradeNames;
#endif
		UpgradeMaskType owned = hero->getObjectCompletedUpgradeMask();
		owned.set(hero->getControllingPlayer()->getCompletedUpgradeMask());
		std::vector<const UpgradeTemplate*> grant;
		for (const auto& name : names)
			if (const auto* upgrade = TheUpgradeCenter->findUpgrade(name))
				if (upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT && !hero->hasUpgrade(upgrade) && !isDesignUpgrade(name))
					grant.push_back(upgrade);
		if (unpause->wouldUpgrade(owned))
			return;
		auto proposed = owned;
		if (!triggers.m_requiresAllTriggers)
		{
			for (const auto* upgrade : grant)
			{
				proposed = owned;
				proposed.set(upgrade->getUpgradeMask());
				if (unpause->wouldUpgrade(proposed))
				{
					hero->giveUpgrade(upgrade);
					return;
				}
			}
			continue;
		}
		for (const auto* upgrade : grant)
			proposed.set(upgrade->getUpgradeMask());
		if (!unpause->wouldUpgrade(proposed))
			continue;
		for (const auto* upgrade : grant)
			hero->giveUpgrade(upgrade);
		return;
	}
}

}

void parseDefinition(INI* ini)
{
	static const FieldParse fields[] =
	{
		{ "CreateAHeroMapModeUpgradeName", INI::parseAsciiString, nullptr, offsetof(SystemData, mapModeUpgradeName) },
		{ "CreateAHeroGameModeUpgradeName", INI::parseAsciiString, nullptr, offsetof(SystemData, gameModeUpgradeName) },
		{ "CanBuildCreateAHeroUpgradeName", INI::parseAsciiString, nullptr, offsetof(SystemData, canBuildUpgradeName) },
		{ "CommandSetTemplate", INI::parseAsciiString, nullptr, offsetof(SystemData, commandSetTemplate) },
		{ "StratigicDefeatStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, strategicDefeatStatName) },
		{ "StratigicVictoryStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, strategicVictoryStatName) },
		{ "StratigicMPDefeatStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, strategicMPDefeatStatName) },
		{ "StratigicMPVictoryStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, strategicMPVictoryStatName) },
		{ "SkirmishDefeatStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, skirmishDefeatStatName) },
		{ "SkirmishVictoryStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, skirmishVictoryStatName) },
		{ "OpenPlayDefeatStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, openPlayDefeatStatName) },
		{ "OpenPlayVictoryStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, openPlayVictoryStatName) },
		{ "StratigicCampainVictoryStatName", INI::parseAsciiString, nullptr, offsetof(SystemData, strategicCampaignVictoryStatName) },
		{ "WeaponGroupName", INI::parseAsciiString, nullptr, offsetof(SystemData, weaponGroupName) },
		{ "SelectedCheerAninName", INI::parseAsciiString, nullptr, offsetof(SystemData, selectedCheerAnimName) },
		{ "ExamineWeaponAninName", INI::parseAsciiString, nullptr, offsetof(SystemData, examineWeaponAnimName) },
		{ "ExamineSelfAninName", INI::parseAsciiString, nullptr, offsetof(SystemData, examineSelfAnimName) },
		{ "ExamineAnimTweakValue", INI::parseInt, nullptr, offsetof(SystemData, examineAnimTweakValue) },
		{ "SpecialAnimPercentChance", INI::parseReal, nullptr, offsetof(SystemData, specialAnimPercentChance) },
		{ "HeroRevivalDiscount", parsePercentInt, nullptr, offsetof(SystemData, heroRevivalDiscount) },
		{ "SpecialPowerDiscountPerLevel", parsePercentInt, nullptr, offsetof(SystemData, specialPowerDiscountPerLevel) },
		{ "CreateAHeroBling", parseBlingBlock, nullptr, 0 },
		{ "CreateAHeroBlingBinder", parseBlingBinderBlock, nullptr, 0 },
		{ "CreateAHeroClass", parseClassBlock, nullptr, 0 },
		{ nullptr, nullptr, nullptr, 0 }
	};
	s_data = SystemData{};
	ini->initFromINI(&s_data, fields);
	s_data.loaded = TRUE;
}

static void parseColorMask(INI* ini)
{
	struct Mask
	{
		AsciiString base;
		AsciiString texture;
	} mask;
	static const FieldParse fields[] =
	{
		{ "BaseTexture", INI::parseAsciiString, nullptr, offsetof(Mask, base) },
		{ "HouseTexture", INI::parseAsciiString, nullptr, offsetof(Mask, texture) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&mask, fields);
	mask.base.toLower();
	if (!mask.base.isEmpty() && !mask.texture.isEmpty())
		s_colorMasks[mask.base.str()] = mask.texture;
}

AsciiString findColorMask(AsciiString baseTexture)
{
	baseTexture.toLower();
	const auto found = s_colorMasks.find(baseTexture.str());
	return found != s_colorMasks.end() ? found->second : AsciiString::TheEmptyString;
}

void loadHouseColors()
{
	s_colorMasks.clear();
	if (RetailINIStartup::loadSubsystem("TheHouseColorSystem", nullptr, "HouseColor", parseColorMask))
		return;
	const char* path = "Data\\INI\\HouseColor.ini";
	if (TheFileSystem->doesFileExist(path))
	{
		INI ini;
		ini.load(path, INI_LOAD_OVERWRITE, nullptr, "HouseColor", parseColorMask);
	}
}

void load()
{
	if (!RetailFileLayers::enabled() && !INIAudit::isEnabled())
		return;
	s_data = SystemData{};
	const char* path = "Data\\INI\\CreateAHeroSystem.ini";
	if (!TheFileSystem || !TheFileSystem->doesFileExist(path))
		return;
	INI ini;
	ini.load(AsciiString(path), INI_LOAD_OVERWRITE, nullptr, "CreateAHeroSystem", parseDefinition);
}

void resetAllPlayers()
{
	for (Int i = 0; i < MAX_PLAYER_COUNT; ++i)
		resetPlayer(i);
}

void resetPlayer(Int playerIndex)
{
	if (playerIndex < 0 || playerIndex >= MAX_PLAYER_COUNT)
		return;
	Player* player = ThePlayerList ? ThePlayerList->getNthPlayer(playerIndex) : nullptr;
	if (!player)
		return;
	player->createAHeroSelection() = CreateAHeroRules::SelectionData{};
	player->setHasCreateAHeroSelection(FALSE);
}

Bool isLoaded() { return s_data.loaded; }
const AsciiString& getMapModeUpgradeName() { return s_data.mapModeUpgradeName; }
const AsciiString& getGameModeUpgradeName() { return s_data.gameModeUpgradeName; }
const AsciiString& getCanBuildUpgradeName() { return s_data.canBuildUpgradeName; }
const AsciiString& getCommandSetTemplate() { return s_data.commandSetTemplate; }
Int getHeroRevivalDiscount() { return s_data.heroRevivalDiscount; }
Int getSpecialPowerDiscountPerLevel() { return s_data.specialPowerDiscountPerLevel; }
const std::vector<CreateAHeroBlingDef>& getBlings() { return s_data.blings; }
const std::vector<CreateAHeroBlingBinderDef>& getBlingBinders() { return s_data.blingBinders; }
const std::vector<CreateAHeroClassDef>& getClasses() { return s_data.classes; }
std::vector<const CommandButton*> getDesignerPowerButtons() { return collectDesignerPowerButtons(); }
std::vector<AsciiString> getGroupUpgrades(const AsciiString& groupName) { return groupUpgrades(groupName); }

const CreateAHeroClassDef* findClassByUpgrade(const AsciiString& classUpgrade)
{
	for (const CreateAHeroClassDef& c : s_data.classes)
	{
		if (c.upgradeName.compareNoCase(classUpgrade) == 0)
			return &c;
	}
	return nullptr;
}

const CreateAHeroSubClassDef* findSubClassByUpgrade(const CreateAHeroClassDef* heroClass, const AsciiString& subClassUpgrade)
{
	if (!heroClass)
		return nullptr;
	for (const CreateAHeroSubClassDef& s : heroClass->subClasses)
	{
		if (s.upgradeName.compareNoCase(subClassUpgrade) == 0)
			return &s;
	}
	return nullptr;
}

const CreateAHeroBlingDef* findBlingByUpgrade(const AsciiString& blingUpgrade)
{
	for (const CreateAHeroBlingDef& b : s_data.blings)
	{
		if (b.blingUpgradeName.compareNoCase(blingUpgrade) == 0)
			return &b;
	}
	return nullptr;
}

Bool buildDefaultSelection(const AsciiString& classUpgrade, const AsciiString& subClassUpgrade, CreateAHeroRules::SelectionData& out)
{
	const CreateAHeroClassDef* heroClass = findClassByUpgrade(classUpgrade);
	const CreateAHeroSubClassDef* sub = findSubClassByUpgrade(heroClass, subClassUpgrade);
	if (!heroClass || !sub)
		return FALSE;
	out = CreateAHeroRules::SelectionData{};
	out.classUpgrade = heroClass->upgradeName.str();
	out.subClassUpgrade = sub->upgradeName.str();
	out.heroName = sub->nameTag.str();
	for (const AsciiString& defBling : sub->defaultBlingUpgrades)
		out.blingUpgrades.emplace_back(defBling.str());
	for (const CreateAHeroAttributeDef& attr : sub->attributes)
	{
		if (!attr.defaultValueUpgrade.isEmpty())
			out.attributeUpgrades.emplace_back(attr.defaultValueUpgrade.str());
	}
	out.primaryColor[0] = static_cast<int>(sub->defaultPrimaryColor.red * 255.0f + 0.5f);
	out.primaryColor[1] = static_cast<int>(sub->defaultPrimaryColor.green * 255.0f + 0.5f);
	out.primaryColor[2] = static_cast<int>(sub->defaultPrimaryColor.blue * 255.0f + 0.5f);
	out.secondaryColor[0] = static_cast<int>(sub->defaultSecondaryColor.red * 255.0f + 0.5f);
	out.secondaryColor[1] = static_cast<int>(sub->defaultSecondaryColor.green * 255.0f + 0.5f);
	out.secondaryColor[2] = static_cast<int>(sub->defaultSecondaryColor.blue * 255.0f + 0.5f);
	out.tertiaryColor[0] = static_cast<int>(sub->defaultTertiaryColor.red * 255.0f + 0.5f);
	out.tertiaryColor[1] = static_cast<int>(sub->defaultTertiaryColor.green * 255.0f + 0.5f);
	out.tertiaryColor[2] = static_cast<int>(sub->defaultTertiaryColor.blue * 255.0f + 0.5f);
	return TRUE;
}

Bool isPowerButtonLegalForSelection(
	const CommandButton* button,
	const CreateAHeroRules::SelectionData& sel,
	Int selectedLevel,
	const std::vector<std::string>& chosenBefore)
{
	if (!button || button->getCreateAHeroUIAllowableUpgrades().empty())
		return FALSE;
	std::vector<std::string> allowable;
	for (const AsciiString& u : button->getCreateAHeroUIAllowableUpgrades())
		allowable.emplace_back(u.str());
	std::vector<std::string> heroUpgrades = { sel.classUpgrade, sel.subClassUpgrade };
	if (!CreateAHeroRules::isPowerAllowedForUpgrades(allowable, heroUpgrades))
		return FALSE;
	return CreateAHeroRules::isPowerEligibleAtLevel(
		button->getCreateAHeroUIMinimumLevel(),
		selectedLevel,
		button->getCreateAHeroUIPrerequisiteButtonName().str(),
		chosenBefore) ? TRUE : FALSE;
}

Int effectivePowerCost(const CommandButton* button, Int selectedLevel)
{
	if (!button)
		return 0;
	return CreateAHeroRules::discountedPowerCost(
		button->getCreateAHeroUICostIfSelected(),
		button->getCreateAHeroUIMinimumLevel(),
		selectedLevel,
		s_data.specialPowerDiscountPerLevel);
}

Int selectionPowerCost(const CreateAHeroRules::SelectionData& selection)
{
	int64_t cost = 0;
	for (size_t i = 0; i < selection.powerButtons.size(); ++i)
		if (!selection.powerButtons[i].empty())
			cost += effectivePowerCost(findButtonByName(selection.powerButtons[i].c_str()), Int(i + 1));
	return Int(std::min(cost, int64_t(std::numeric_limits<Int>::max())));
}

const CreateAHeroRules::SelectionData* getTemplateSelection(const Player* player, const ThingTemplate* unit)
{
#if !RTS_GENERALS
	if (player && unit && unit->isKindOf(KINDOF_CREATE_A_HERO))
		return getPlayerSelection(player->getPlayerIndex());
#endif
	return nullptr;
}

Int selectedPowerRank(const Object* hero, const CommandButton* button)
{
	if (!hero || !button)
		return 0;
	const auto *selection = getTemplateSelection(hero->getControllingPlayer(), hero->getHeroIdentityTemplate());
	if (!selection)
		return 0;
	const auto &powers = selection->powerButtons;
	const auto chosen = std::find(powers.begin(), powers.end(), button->getName().str());
	return chosen == powers.end() ? 0 : Int(chosen - powers.begin() + 1);
}

Bool validateSelection(
	const CreateAHeroRules::SelectionData& sel,
	const AsciiString& factionName,
	CreateAHeroRules::SelectionData& normalized)
{
	if (!s_data.loaded || sel.empty())
		return FALSE;
	if (sel.blingUpgrades.size() > CreateAHeroRules::MAX_BLING_COUNT ||
		sel.attributeUpgrades.size() > CreateAHeroRules::MAX_ATTRIBUTE_COUNT ||
		sel.powerButtons.size() > CreateAHeroRules::MAX_POWER_COUNT ||
		sel.heroName.size() > CreateAHeroRules::MAX_HERO_NAME_LENGTH)
		return FALSE;
	for (int i = 0; i < 3; ++i)
	{
		if (sel.primaryColor[i] < 0 || sel.primaryColor[i] > 255 ||
			sel.secondaryColor[i] < 0 || sel.secondaryColor[i] > 255 ||
			sel.tertiaryColor[i] < 0 || sel.tertiaryColor[i] > 255)
			return FALSE;
	}
	const CreateAHeroClassDef* heroClass = findClassByUpgrade(AsciiString(sel.classUpgrade.c_str()));
	const CreateAHeroSubClassDef* sub = findSubClassByUpgrade(heroClass, AsciiString(sel.subClassUpgrade.c_str()));
	if (!heroClass || !sub)
		return FALSE;
	if (!factionName.isEmpty())
	{
		std::vector<std::string> usable;
		for (const AsciiString& f : sub->usableFactions)
			usable.emplace_back(f.str());
		if (!CreateAHeroRules::isFactionAllowed(usable, factionName.str()))
			return FALSE;
	}

	normalized = sel;
	normalized.classUpgrade = heroClass->upgradeName.str();
	normalized.subClassUpgrade = sub->upgradeName.str();

	std::map<std::string, std::string> blingByGroup;
	for (const AsciiString& defBling : sub->defaultBlingUpgrades)
	{
		if (const CreateAHeroBlingDef* b = findBlingByUpgrade(defBling))
			blingByGroup[b->groupName.str()] = b->blingUpgradeName.str();
	}
	std::set<std::string> explicitBlingGroups;
	for (const std::string& chosen : sel.blingUpgrades)
	{
		const AsciiString chosenAscii(chosen.c_str());
		if (findUpgradeIndex(sub->blingUpgrades, chosenAscii) < 0)
			return FALSE;
		const CreateAHeroBlingDef* b = findBlingByUpgrade(chosenAscii);
		if (!b)
			return FALSE;
		if (!explicitBlingGroups.insert(b->groupName.str()).second)
			return FALSE;
		blingByGroup[b->groupName.str()] = b->blingUpgradeName.str();
	}
	normalized.blingUpgrades.clear();
	for (const auto& kv : blingByGroup)
		normalized.blingUpgrades.push_back(kv.second);

	std::vector<std::vector<AsciiString>> attrGroupLists;
	attrGroupLists.reserve(sub->attributes.size());
	for (const CreateAHeroAttributeDef& attr : sub->attributes)
		attrGroupLists.push_back(groupUpgrades(attr.groupName));

	std::vector<Int> explicitAttrIdx(sub->attributes.size(), -1);
	for (const std::string& chosenAttr : sel.attributeUpgrades)
	{
		const AsciiString chosenAscii(chosenAttr.c_str());
		Bool matched = FALSE;
		for (size_t i = 0; i < sub->attributes.size(); ++i)
		{
			const Int idx = findUpgradeIndex(attrGroupLists[i], chosenAscii);
			if (idx >= 0)
			{
				if (explicitAttrIdx[i] >= 0)
					return FALSE;
				explicitAttrIdx[i] = idx;
				matched = TRUE;
				break;
			}
		}
		if (!matched)
			return FALSE;
	}

	std::vector<CreateAHeroRules::AttributeRange> ranges;
	std::vector<int> chosenIndices;
	std::vector<std::string> resolvedAttributes;
	for (size_t i = 0; i < sub->attributes.size(); ++i)
	{
		const CreateAHeroAttributeDef& attr = sub->attributes[i];
		const std::vector<AsciiString>& groupList = attrGroupLists[i];
		const Int minIdx = std::max(0, findUpgradeIndex(groupList, attr.minValueUpgrade));
		const Int maxIdx = std::max(minIdx, findUpgradeIndex(groupList, attr.maxValueUpgrade));
		const Int defIdx = std::clamp(findUpgradeIndex(groupList, attr.defaultValueUpgrade), minIdx, maxIdx);
		const Int pickedIdx = explicitAttrIdx[i] >= 0 ? explicitAttrIdx[i] : defIdx;
		ranges.push_back({ attr.groupName.str(), minIdx, maxIdx, defIdx });
		chosenIndices.push_back(pickedIdx);
		if (pickedIdx >= 0 && static_cast<size_t>(pickedIdx) < groupList.size())
			resolvedAttributes.emplace_back(groupList[pickedIdx].str());
	}
	if (!ranges.empty() && !CreateAHeroRules::validateAttributeSpend(ranges, chosenIndices, sub->spendableAttributePoints))
		return FALSE;
	normalized.attributeUpgrades = std::move(resolvedAttributes);

	std::vector<std::string> validatedPowers;
	for (size_t i = 0; i < sel.powerButtons.size(); ++i)
	{
		if (sel.powerButtons[i].empty())
		{
			validatedPowers.emplace_back();
			continue;
		}
		const CommandButton* btn = findButtonByName(AsciiString(sel.powerButtons[i].c_str()));
		const Int levelSlot = static_cast<Int>(i) + 1;
		if (!isPowerButtonLegalForSelection(btn, normalized, levelSlot, validatedPowers))
			return FALSE;
		for (const std::string& prev : validatedPowers)
		{
			if (CreateAHeroRules::equalsIgnoreCase(prev, btn->getName().str()))
				return FALSE;
		}
		validatedPowers.emplace_back(btn->getName().str());
	}
	while (!validatedPowers.empty() && validatedPowers.back().empty())
		validatedPowers.pop_back();
	normalized.powerButtons = std::move(validatedPowers);
	return TRUE;
}

AsciiString encodeSelectionCompact(const CreateAHeroRules::SelectionData& sel)
{
	if (!s_data.loaded || sel.empty())
		return AsciiString::TheEmptyString;
	CreateAHeroRules::CompactSelection compact;
	for (size_t ci = 0; ci < s_data.classes.size(); ++ci)
	{
		if (s_data.classes[ci].upgradeName.compareNoCase(sel.classUpgrade.c_str()) == 0)
		{
			compact.classIndex = static_cast<int>(ci);
			for (size_t si = 0; si < s_data.classes[ci].subClasses.size(); ++si)
			{
				if (s_data.classes[ci].subClasses[si].upgradeName.compareNoCase(sel.subClassUpgrade.c_str()) == 0)
				{
					compact.subClassIndex = static_cast<int>(si);
					break;
				}
			}
			break;
		}
	}
	if (compact.classIndex < 0 || compact.subClassIndex < 0)
		return AsciiString::TheEmptyString;
	const CreateAHeroSubClassDef& sub = s_data.classes[compact.classIndex].subClasses[compact.subClassIndex];
	for (const std::string& b : sel.blingUpgrades)
	{
		const Int idx = findUpgradeIndex(sub.blingUpgrades, AsciiString(b.c_str()));
		if (idx < 0)
			return AsciiString::TheEmptyString;
		compact.blingIndices.push_back(idx);
	}
	for (const CreateAHeroAttributeDef& attr : sub.attributes)
	{
		const std::vector<AsciiString> groupList = groupUpgrades(attr.groupName);
		Int idx = findUpgradeIndex(groupList, attr.defaultValueUpgrade);
		for (const std::string& chosen : sel.attributeUpgrades)
		{
			const Int found = findUpgradeIndex(groupList, AsciiString(chosen.c_str()));
			if (found >= 0)
			{
				idx = found;
				break;
			}
		}
		if (idx < 0)
			return AsciiString::TheEmptyString;
		compact.attributeIndices.push_back(idx);
	}
	const std::vector<const CommandButton*> designerPowers = collectDesignerPowerButtons();
	for (const std::string& p : sel.powerButtons)
	{
		if (p.empty())
		{
			compact.powerIndices.push_back(emptyPowerIndex);
			continue;
		}
		int found = -1;
		for (size_t pi = 0; pi < designerPowers.size(); ++pi)
		{
			if (designerPowers[pi]->getName().compareNoCase(p.c_str()) == 0)
			{
				found = static_cast<int>(pi);
				break;
			}
		}
		if (found < 0 || found >= emptyPowerIndex)
			return AsciiString::TheEmptyString;
		compact.powerIndices.push_back(found);
	}
	for (int i = 0; i < 3; ++i)
	{
		compact.primaryColor[i] = sel.primaryColor[i];
		compact.secondaryColor[i] = sel.secondaryColor[i];
		compact.tertiaryColor[i] = sel.tertiaryColor[i];
	}
	compact.heroName = sel.heroName;
	return AsciiString(CreateAHeroRules::encodeCompact(compact).c_str());
}

Bool decodeSelectionCompact(std::string_view encoded, CreateAHeroRules::SelectionData& out)
{
	out = CreateAHeroRules::SelectionData{};
	if (!s_data.loaded)
		return FALSE;
	CreateAHeroRules::CompactSelection compact;
	if (!CreateAHeroRules::decodeCompact(encoded, compact))
		return FALSE;
	if (compact.classIndex < 0 || static_cast<size_t>(compact.classIndex) >= s_data.classes.size())
		return FALSE;
	const CreateAHeroClassDef& heroClass = s_data.classes[compact.classIndex];
	if (compact.subClassIndex < 0 || static_cast<size_t>(compact.subClassIndex) >= heroClass.subClasses.size())
		return FALSE;
	const CreateAHeroSubClassDef& sub = heroClass.subClasses[compact.subClassIndex];
	out.classUpgrade = heroClass.upgradeName.str();
	out.subClassUpgrade = sub.upgradeName.str();
	out.heroName = compact.heroName;
	for (int bIdx : compact.blingIndices)
	{
		if (bIdx < 0 || static_cast<size_t>(bIdx) >= sub.blingUpgrades.size())
			return FALSE;
		out.blingUpgrades.emplace_back(sub.blingUpgrades[bIdx].str());
	}
	if (!compact.attributeIndices.empty())
	{
		if (compact.attributeIndices.size() != sub.attributes.size())
			return FALSE;
		for (size_t i = 0; i < sub.attributes.size(); ++i)
		{
			const std::vector<AsciiString> groupList = groupUpgrades(sub.attributes[i].groupName);
			const int aIdx = compact.attributeIndices[i];
			if (aIdx < 0 || static_cast<size_t>(aIdx) >= groupList.size())
				return FALSE;
			out.attributeUpgrades.emplace_back(groupList[aIdx].str());
		}
	}
	const std::vector<const CommandButton*> designerPowers = collectDesignerPowerButtons();
	for (int pIdx : compact.powerIndices)
	{
		if (pIdx == emptyPowerIndex)
		{
			out.powerButtons.emplace_back();
			continue;
		}
		if (pIdx < 0 || static_cast<size_t>(pIdx) >= designerPowers.size())
			return FALSE;
		out.powerButtons.emplace_back(designerPowers[pIdx]->getName().str());
	}
	for (int i = 0; i < 3; ++i)
	{
		out.primaryColor[i] = compact.primaryColor[i];
		out.secondaryColor[i] = compact.secondaryColor[i];
		out.tertiaryColor[i] = compact.tertiaryColor[i];
	}
	return TRUE;
}

void setPlayerSelection(Int playerIndex, const CreateAHeroRules::SelectionData& sel)
{
	if (playerIndex < 0 || playerIndex >= MAX_PLAYER_COUNT)
		return;
	if (sel.empty())
	{
		resetPlayer(playerIndex);
		return;
	}
	Player* player = ThePlayerList ? ThePlayerList->getNthPlayer(playerIndex) : nullptr;
	if (!player)
		return;
	player->createAHeroSelection() = sel;
	player->setHasCreateAHeroSelection(TRUE);
}

static Bool decodeValidatedSelection(std::string_view encoded, const AsciiString& faction, CreateAHeroRules::SelectionData& normalized)
{
	if (encoded.empty() || encoded.size() > CreateAHeroRules::MAX_ENCODED_LENGTH ||
		encoded.find('\0') != std::string_view::npos)
		return FALSE;
	CreateAHeroRules::SelectionData decoded;
	const Bool parsed = encoded.front() == '~'
		? decodeSelectionCompact(encoded, decoded)
		: CreateAHeroRules::decodeSelection(encoded, decoded);
	return parsed && validateSelection(decoded, faction, normalized);
}

AsciiString validateSetupSelection(std::string_view encoded, const GameSlot& slot)
{
	const Int side = slot.getPlayerTemplate();
	if (!RetailFileLayers::enabled() || !slot.isOccupied() || side < PLAYERTEMPLATE_RANDOM ||
		!ThePlayerTemplateStore || side >= ThePlayerTemplateStore->getPlayerTemplateCount())
		return AsciiString::TheEmptyString;
	const PlayerTemplate* faction = side >= 0 ? ThePlayerTemplateStore->getNthPlayerTemplate(side) : nullptr;
	CreateAHeroRules::SelectionData normalized;
	if (!decodeValidatedSelection(encoded, faction ? faction->getSide() : AsciiString::TheEmptyString, normalized))
		return AsciiString::TheEmptyString;
	return encodeSelectionCompact(normalized);
}

Bool setPlayerSelectionEncoded(Int playerIndex, const AsciiString& encoded, const AsciiString& factionName)
{
	if (playerIndex < 0 || playerIndex >= MAX_PLAYER_COUNT)
		return FALSE;
	CreateAHeroRules::SelectionData normalized;
	if (!decodeValidatedSelection(encoded.str(), factionName, normalized))
	{
		resetPlayer(playerIndex);
		return FALSE;
	}
	setPlayerSelection(playerIndex, normalized);
	return TRUE;
}

const CreateAHeroRules::SelectionData* getPlayerSelection(Int playerIndex)
{
	if (playerIndex < 0 || playerIndex >= MAX_PLAYER_COUNT || !ThePlayerList)
		return nullptr;
	const Player* player = ThePlayerList->getNthPlayer(playerIndex);
	if (!player || !player->hasCreateAHeroSelection())
		return nullptr;
	return &player->createAHeroSelection();
}

AsciiString getPlayerSelectionEncoded(Int playerIndex)
{
	const CreateAHeroRules::SelectionData* sel = getPlayerSelection(playerIndex);
	if (!sel)
		return AsciiString::TheEmptyString;
	const AsciiString compact = encodeSelectionCompact(*sel);
	if (!compact.isEmpty())
		return compact;
	return AsciiString(CreateAHeroRules::encodeSelection(*sel).c_str());
}

void ingestGameInfo(const GameInfo* gameInfo)
{
	if (!RetailFileLayers::enabled())
		return;
	resetAllPlayers();
	if (!gameInfo || !ThePlayerList)
		return;
	for (Int slotIdx = 0; slotIdx < MAX_SLOTS; ++slotIdx)
	{
		const GameSlot* slot = gameInfo->getConstSlot(slotIdx);
		if (!slot || slot->getCreateAHeroConfig().isEmpty())
			continue;
		Player* player = ThePlayerList->getPlayerFromSlotIndex(slotIdx);
		const PlayerTemplate* faction = player ? player->getPlayerTemplate() : nullptr;
		if (player && faction)
			setPlayerSelectionEncoded(player->getPlayerIndex(), slot->getCreateAHeroConfig(), faction->getSide());
	}
}

Bool applyToHero(Object* hero)
{
	if (!RetailFileLayers::enabled() || !s_data.loaded || !hero || !hero->getTemplate())
		return FALSE;
	if (hero->getTemplate()->getName().compareNoCase("CreateAHero") != 0)
		return FALSE;
	const Player* player = hero->getControllingPlayer();
	if (!player)
		return FALSE;
	const CreateAHeroRules::SelectionData* sel = getPlayerSelection(player->getPlayerIndex());
	if (!sel || sel->empty())
		return FALSE;

	const auto makeColor = [](const int* rgb)
	{
		return GameMakeColor(rgb[0], rgb[1], rgb[2], 255);
	};
	hero->setCreateAHeroAppearance(AsciiString(sel->heroName.c_str()),
		makeColor(sel->primaryColor), makeColor(sel->secondaryColor), makeColor(sel->tertiaryColor));

	grantNamedUpgrade(hero, s_data.gameModeUpgradeName);
	grantNamedUpgrade(hero, AsciiString(sel->classUpgrade.c_str()));
	grantNamedUpgrade(hero, AsciiString(sel->subClassUpgrade.c_str()));
	for (const std::string& bling : sel->blingUpgrades)
		grantNamedUpgrade(hero, AsciiString(bling.c_str()));
	for (const std::string& attr : sel->attributeUpgrades)
		grantNamedUpgrade(hero, AsciiString(attr.c_str()));
	grantPowerUpgrades(hero, 0, hero->getExperienceTracker()->getRank());
	const AsciiString encoded = encodeSelectionCompact(*sel);
	if (!encoded.isEmpty())
	{
		AsciiString name(COMMAND_SET_PREFIX.data());
		name.concat(encoded);
		hero->setCommandSetStringOverride(name);
	}
	return TRUE;
}

void grantPowerUpgrades(Object* hero, Int previousRank, Int rank)
{
#if !RTS_GENERALS
	if (!hero || !hero->getCreateAHeroColors() || !TheUpgradeCenter)
		return;
	const auto* sel = getTemplateSelection(hero->getControllingPlayer(), hero->getHeroIdentityTemplate());
	if (!sel)
		return;
	for (Int i = std::max(0, previousRank); i < std::min(rank, Int(sel->powerButtons.size())); ++i)
	{
		const auto &power = sel->powerButtons[i];
		const CommandButton* btn = power.empty() ? nullptr : findButtonByName(power.c_str());
		if (!btn)
			continue;
		if (const UpgradeTemplate* upg = btn->getUpgradeTemplate())
		{
			if (upg->getUpgradeType() == UPGRADE_TYPE_OBJECT && !hero->hasUpgrade(upg))
				hero->giveUpgrade(upg);
		}
		for (const UpgradeTemplate* needed : btn->getNeededUpgrades())
		{
			if (needed && needed->getUpgradeType() == UPGRADE_TYPE_OBJECT && !hero->hasUpgrade(needed))
				hero->giveUpgrade(needed);
		}
		enableAuthoredPower(hero, btn->getSpecialPowerTemplate());
	}
#endif
}

Bool populateCommandSet(CommandCatalog& catalog, CommandSet& commands)
{
	const char* encoded = commands.getName().str() + COMMAND_SET_PREFIX.size();
	CreateAHeroRules::SelectionData selection;
	if (!decodeValidatedSelection(encoded, AsciiString::TheEmptyString, selection))
		return FALSE;
	const CommandSet* base = catalog.findCommandSet(s_data.commandSetTemplate);
	if (!base)
		return FALSE;
	Int nextPower = 0;
	while (nextPower < CommandButtonRules::RETAIL_COMMANDS_PER_SET && base->getCommandButton(nextPower))
		++nextPower;
	for (Int i = 0; i < CommandButtonRules::RETAIL_COMMANDS_PER_SET; ++i)
		commands.setCommandButton(i, base->getCommandButton(i));
	for (const std::string& power : selection.powerButtons)
	{
		if (power.empty())
			continue;
		while (nextPower >= 6 && nextPower < CommandButtonRules::RETAIL_COMMANDS_PER_SET && base->getCommandButton(nextPower))
			++nextPower;
		if (nextPower == CommandButtonRules::RETAIL_COMMANDS_PER_SET)
			return FALSE;
		commands.setCommandButton(nextPower++, catalog.findCommandButton(power.c_str()));
	}
	return TRUE;
}

void xferPlayer(const Player* player, Xfer* xfer)
{
	if (!player)
		return;
	const Int index = player->getPlayerIndex();
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return;
	Bool hasSel = player->hasCreateAHeroSelection();
	xfer->xferBool(&hasSel);
	if (!hasSel)
	{
		if (xfer->getXferMode() == XFER_LOAD)
			resetPlayer(index);
		return;
	}
	CreateAHeroRules::SelectionData& sel = player->createAHeroSelection();
	if (xfer->getXferMode() == XFER_LOAD)
	{
		sel = CreateAHeroRules::SelectionData{};
		player->setHasCreateAHeroSelection(TRUE);
	}
	auto xferStr = [&](std::string& value)
	{
		AsciiString tmp(value.c_str());
		xfer->xferAsciiString(&tmp);
		if (xfer->getXferMode() == XFER_LOAD)
			value = tmp.str();
	};
	auto xferVec = [&](std::vector<std::string>& vec, size_t maxCount)
	{
		UnsignedInt count = static_cast<UnsignedInt>(vec.size());
		xfer->xferUnsignedInt(&count);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			if (count > maxCount)
				throw XFER_READ_ERROR;
			vec.resize(count);
		}
		for (std::string& item : vec)
			xferStr(item);
	};
	xferStr(sel.classUpgrade);
	xferStr(sel.subClassUpgrade);
	xferStr(sel.heroName);
	xferVec(sel.blingUpgrades, CreateAHeroRules::MAX_BLING_COUNT);
	xferVec(sel.attributeUpgrades, CreateAHeroRules::MAX_ATTRIBUTE_COUNT);
	xferVec(sel.powerButtons, CreateAHeroRules::MAX_POWER_COUNT);
	for (Int c = 0; c < 3; ++c)
	{
		Int p = sel.primaryColor[c];
		Int s = sel.secondaryColor[c];
		Int t = sel.tertiaryColor[c];
		xfer->xferInt(&p);
		xfer->xferInt(&s);
		xfer->xferInt(&t);
		if (xfer->getXferMode() == XFER_LOAD)
		{
			sel.primaryColor[c] = p;
			sel.secondaryColor[c] = s;
			sel.tertiaryColor[c] = t;
		}
	}
}

}
