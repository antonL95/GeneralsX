#include "PreRTS.h"

#define DEFINE_LOCOMOTORSET_NAMES

#include "Common/BitFlagsIO.h"
#include "Common/HordePlacement.h"
#include "GameLogic/Module/GeometryUpgrade.h"
#include "GameLogic/Module/GrantUpgradeCreate.h"
#include "Common/Player.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/HordeEntryRules.h"
#include "GameLogic/Locomotor.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/KnockbackRules.h"
#include "GameLogic/QuarrelRules.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/HordeWorkerAIUpdate.h"
#include "GameLogic/Module/DozerAIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/HordeMelee.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Pathfinder/Path.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/ExperienceTracker.h"
#include "Common/GameState.h"
#include "Common/RetailSaveBlocks.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"
#include "GameLogic/WeaponSetFlags.h"
#include "Lib/trig.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/RotwkModifierModules.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <sstream>
#include <string>
#include <utility>
#include "Common/RetailRegistryDump.h"

Bool HordeContain::allowsBannerSpawn(const Object* horde)
{
	const Object* building = horde;
	while (const Object* container = building->getContainedBy())
		building = container;
	if (!building->isKindOf(KINDOF_STRUCTURE))
		return TRUE;
	for (BehaviorModule** module = building->getBehaviorModules(); *module; ++module)
		if ((*module)->getModuleNameKey() == NAMEKEY("AllowBannerSpawnUpgrade"))
			return (*module)->getUpgrade()->isAlreadyUpgraded();
	return TRUE;
}

namespace
{
std::vector<std::string> readAttributeTokens(INI* ini)
{
	std::vector<std::string> tokens;
	while (const char* token = ini->getNextTokenOrNull(INI::getSepsColon()))
		tokens.emplace_back(token);
	return tokens;
}

Int weaponConditionIndex(const std::string& name)
{
	if (name.empty())
		return -1;
	return INI::scanIndexList(name.c_str(), WeaponSetFlags::getBitNames());
}

const BannerCarrierUpdateModuleData* findBannerData(const ThingTemplate* type)
{
	if (!type)
		return nullptr;
	const auto& modules = type->getBehaviorModuleInfo();
	for (Int index = 0; index < modules.getCount(); ++index)
		if (modules.getNthName(index).compareNoCase("BannerCarrierUpdate") == 0)
			return static_cast<const BannerCarrierUpdateModuleData*>(modules.getNthData(index));
	return nullptr;
}

bool isAttackingMelee(const Object* member)
{
	const auto* weapon = member->getCurrentWeapon();
	const auto* ai = member->getAI();
	return !member->isEffectivelyDead() && weapon && weapon->isContactWeapon() && ai && ai->isAttacking();
}

bool bannerUpgradeComplete(const Object* source, const BannerCarrierUpdateModuleData& banner)
{
	if (banner.m_upgradeRequired.isEmpty())
		return true;
	const auto* upgrade = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(banner.m_upgradeRequired) : nullptr;
	if (!upgrade)
		return false;
	const auto* owner = source->getControllingPlayer();
	return upgrade->getUpgradeType() == UPGRADE_TYPE_PLAYER ? owner && owner->hasUpgradeComplete(upgrade) : source->hasUpgrade(upgrade);
}
}

HordeContainModuleData::HordeContainModuleData()
{
	SET_ALL_KINDOFMASK_BITS(m_allowInsideKindOf);
	m_randomOffset.x = 0.0f;
	m_randomOffset.y = 0.0f;
	m_leaderPosition.zero();
	m_bannerCarrierHordeDeathType = DEATH_TYPE_FLAGS_NONE;
	m_frontAngle = 360.0f;
	m_meleeAttackLeashDistance = 0.0f;
	m_backUpMinDistance = 0.0f;
	m_backUpMaxDistance = 0.0f;
	m_backupPercentage = 0.0f;
	m_cowerRadius = 0.0f;
	m_visionRearOverride = -1.0f;
	m_visionSideOverride = -1.0f;
	m_backUpMinDelayTime = 0;
	m_backUpMaxDelayTime = 0;
	m_flankedDelay = 0;
	m_flankedDuration = 5 * LOGICFRAMES_PER_SECOND;
	m_minimumHordeSize = 0;
	m_leaderRank = 0;
	m_splitHordeNumber = 0;
	m_forcedLocomotorSet = -1;
	m_bannerCarrierMinLevel = 1;
	m_showPips = FALSE;
	m_thisFormationIsTheMainFormation = TRUE;
	m_bannerCarrierDestroyHordeOnDeath = FALSE;
	m_isPorcupineFormation = FALSE;
	m_machineAllowed = FALSE;
	m_useSlowHordeMovement = FALSE;
	m_rankSplit = FALSE;
	m_notComboFormation = FALSE;
	m_useMarchingAnims = FALSE;
}

void HordeContainModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse dataFieldParse[] =
	{
		{ "InitialPayload", parseInitialPayload, nullptr, 0 },
		{ "Slots", parseSlots, nullptr, 0 },
		{ "ManualPickUpFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof( HordeContainModuleData, m_manualPickUpFilter ) },
		{ "ThisFormationIsTheMainFormation", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_thisFormationIsTheMainFormation ) },
		{ "RankInfo", parseRankInfo, nullptr, 0 },
		{ "RanksThatStopAdvance", parseRankList, nullptr, offsetof( HordeContainModuleData, m_ranksThatStopAdvance ) },
		{ "RanksToReleaseWhenAttacking", parseRankList, nullptr, offsetof( HordeContainModuleData, m_ranksToReleaseWhenAttacking ) },
		{ "RanksToJustFreeWhenAttacking", parseRankList, nullptr, offsetof( HordeContainModuleData, m_ranksToJustFreeWhenAttacking ) },
		{ "ComboHorde", parseComboHorde, nullptr, offsetof( HordeContainModuleData, m_comboHordes ) },
		{ "AlternateFormation", INI::parseAsciiString, nullptr, offsetof( HordeContainModuleData, m_alternateFormation ) },
		{ "RandomOffset", INI::parseCoord2D, nullptr, offsetof( HordeContainModuleData, m_randomOffset ) },
		{ "LeaderPosition", INI::parseCoord3D, nullptr, offsetof( HordeContainModuleData, m_leaderPosition ) },
		{ "LeadersAllowed", INI::parseAsciiStringVector, nullptr, offsetof( HordeContainModuleData, m_leadersAllowed ) },
		{ "BannerCarrierPosition", parseBannerCarrierPosition, nullptr, offsetof( HordeContainModuleData, m_bannerCarrierPositions ) },
		{ "BannerCarriersAllowed", INI::parseAsciiStringVector, nullptr, offsetof( HordeContainModuleData, m_bannerCarriersAllowed ) },
		{ "BannerCarrierDestroyHordeOnDeath", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_bannerCarrierDestroyHordeOnDeath ) },
		{ "BannerCarrierHordeDeathType", INI::parseDeathTypeFlags, nullptr, offsetof( HordeContainModuleData, m_bannerCarrierHordeDeathType ) },
		{ "LeaderRank", INI::parseInt, nullptr, offsetof( HordeContainModuleData, m_leaderRank ) },
		{ "BackUpMinDelayTime", INI::parseDurationUnsignedInt, nullptr, offsetof( HordeContainModuleData, m_backUpMinDelayTime ) },
		{ "BackUpMaxDelayTime", INI::parseDurationUnsignedInt, nullptr, offsetof( HordeContainModuleData, m_backUpMaxDelayTime ) },
		{ "BackUpMinDistance", INI::parseReal, nullptr, offsetof( HordeContainModuleData, m_backUpMinDistance ) },
		{ "BackUpMaxDistance", INI::parseReal, nullptr, offsetof( HordeContainModuleData, m_backUpMaxDistance ) },
		{ "BackupPercentage", INI::parsePercentToReal, nullptr, offsetof( HordeContainModuleData, m_backupPercentage ) },
		{ "CowerRadius", INI::parseReal, nullptr, offsetof( HordeContainModuleData, m_cowerRadius ) },
		{ "AttributeModifiers", INI::parseAsciiStringVector, nullptr, offsetof( HordeContainModuleData, m_attributeModifiers ) },
		{ "IsPorcupineFormation", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_isPorcupineFormation ) },
		{ "ForcedLocomotorSet", INI::parseIndexList, TheLocomotorSetNames, offsetof( HordeContainModuleData, m_forcedLocomotorSet ) },
		{ "MachineAllowed", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_machineAllowed ) },
		{ "MachineType", INI::parseAsciiString, nullptr, offsetof( HordeContainModuleData, m_machineType ) },
		{ "UseSlowHordeMovement", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_useSlowHordeMovement ) },
		{ "SplitHorde", parseSplitHorde, nullptr, offsetof( HordeContainModuleData, m_splitHordes ) },
		{ "MeleeAttackLeashDistance", INI::parseReal, nullptr, offsetof( HordeContainModuleData, m_meleeAttackLeashDistance ) },
		{ "EvaEventLastMemberDeath", INI::parseAsciiString, nullptr, offsetof( HordeContainModuleData, m_evaEventLastMemberDeath ) },
		{ "RankSplit", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_rankSplit ) },
		{ "SplitHordeNumber", INI::parseInt, nullptr, offsetof( HordeContainModuleData, m_splitHordeNumber ) },
		{ "NotComboFormation", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_notComboFormation ) },
		{ "UseMarchingAnims", INI::parseBool, nullptr, offsetof( HordeContainModuleData, m_useMarchingAnims ) },
		{ "FrontAngle", INI::parseReal, nullptr, offsetof( HordeContainModuleData, m_frontAngle ) },
		{ "FlankedDelay", INI::parseDurationUnsignedInt, nullptr, offsetof( HordeContainModuleData, m_flankedDelay ) },
		{ "FlankedDuration", INI::parseDurationUnsignedInt, nullptr, offsetof( HordeContainModuleData, m_flankedDuration ) },
		{ "MeleeBehavior", parseMeleeBehavior, nullptr, offsetof( HordeContainModuleData, m_meleeBehavior ) },
		{ "MinimumHordeSize", INI::parseUnsignedInt, nullptr, offsetof( HordeContainModuleData, m_minimumHordeSize ) },
		{ "VisionRearOverride", INI::parsePercentToReal, nullptr, offsetof( HordeContainModuleData, m_visionRearOverride ) },
		{ "VisionSideOverride", INI::parsePercentToReal, nullptr, offsetof( HordeContainModuleData, m_visionSideOverride ) },
		{ "BannerCarrierMinLevel", INI::parseUnsignedByte, nullptr, offsetof( HordeContainModuleData, m_bannerCarrierMinLevel ) },
		{ "LivingWorldOverloadTemplate", INI::parseAsciiString, nullptr, offsetof( HordeContainModuleData, m_livingWorldOverloadTemplate ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
	TransportContainModuleData::buildFieldParse(p);
}

void HordeContainModuleData::parseInitialPayload(INI* ini, void* instance, void*, const void*)
{
	HordeContainModuleData* self = static_cast<HordeContainModuleData*>(instance);
	const char* name = ini->getNextToken();
	const char* countToken = ini->getNextTokenOrNull();
	const Int count = countToken ? INI::scanInt(countToken) : 1;
	if (count < 0)
		throw INI_INVALID_DATA;
	self->m_layout.addPayload(name, count);
}

void HordeContainModuleData::parseSlots(INI* ini, void* instance, void*, const void*)
{
	HordeContainModuleData* self = static_cast<HordeContainModuleData*>(instance);
	self->m_slotCapacity = INI::scanInt(ini->getNextToken());
	self->m_layout.setCapacity(self->m_slotCapacity);
}

void HordeContainModuleData::parseRankInfo(INI* ini, void* instance, void*, const void*)
{
	HordeContainModuleData* self = static_cast<HordeContainModuleData*>(instance);
	RankInfo info;
	if (!HordeAttributes::parseRankInfo(readAttributeTokens(ini), info.rank))
		throw INI_INVALID_DATA;
	info.revokedWeaponCondition = weaponConditionIndex(info.rank.revokedWeaponCondition);
	info.grantedWeaponCondition = weaponConditionIndex(info.rank.grantedWeaponCondition);
	self->m_layout.addRank(info.rank);
	self->m_rankInfos.push_back(std::move(info));
}

void HordeContainModuleData::parseBannerCarrierPosition(INI* ini, void*, void* store, const void*)
{
	HordeBannerCarrierPosition banner;
	if (!HordeAttributes::parseBannerCarrierPosition(readAttributeTokens(ini), banner))
		throw INI_INVALID_DATA;
	static_cast<std::vector<HordeBannerCarrierPosition>*>(store)->push_back(std::move(banner));
}

void HordeContainModuleData::parseSplitHorde(INI* ini, void*, void* store, const void*)
{
	HordeSplit split;
	if (!HordeAttributes::parseSplit(readAttributeTokens(ini), split))
		throw INI_INVALID_DATA;
	static_cast<std::vector<HordeSplit>*>(store)->push_back(std::move(split));
}

void HordeContainModuleData::parseComboHorde(INI* ini, void*, void* store, const void*)
{
	HordeCombo combo;
	if (!HordeAttributes::parseCombo(readAttributeTokens(ini), combo))
		throw INI_INVALID_DATA;
	static_cast<std::vector<HordeCombo>*>(store)->push_back(std::move(combo));
}

void HordeContainModuleData::parseRankList(INI* ini, void*, void* store, const void*)
{
	std::vector<Int>* ranks = static_cast<std::vector<Int>*>(store);
	ranks->clear();
	while (const char* token = ini->getNextTokenOrNull())
		ranks->push_back(atoi(token));
}

void HordeContainModuleData::parseMeleeBehavior(INI* ini, void*, void* store, const void*)
{
	static const FieldParse fields[] =
	{
		{ "FacingBonus", INI::parseReal, nullptr, offsetof( MeleeBehavior, facingBonus ) },
		{ "AngleLimitCos", INI::parseReal, nullptr, offsetof( MeleeBehavior, angleLimitCos ) },
		{ "InnerRange", INI::parseReal, nullptr, offsetof( MeleeBehavior, innerRange ) },
		{ "OuterRange", INI::parseReal, nullptr, offsetof( MeleeBehavior, outerRange ) },
		{ "OuterRangeBuildings", INI::parseReal, nullptr, offsetof( MeleeBehavior, outerRangeBuildings ) },
		{ "IdleModelConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof( MeleeBehavior, idleModelConditions ) },
		{ "DelayUntilIdle", INI::parseDurationUnsignedInt, nullptr, offsetof( MeleeBehavior, delayUntilIdle ) },
		{ "DelayRandomActivateMin", INI::parseDurationUnsignedInt, nullptr, offsetof( MeleeBehavior, delayRandomActivateMin ) },
		{ "DelayRandomActivateMax", INI::parseDurationUnsignedInt, nullptr, offsetof( MeleeBehavior, delayRandomActivateMax ) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	MeleeBehavior behavior;
	behavior.name = ini->getNextAsciiString();
	if (behavior.name.compareNoCase("Amoeba") == 0)
	{
		behavior.facingBonus = 10.0f;
		behavior.angleLimitCos = -0.17f;
		behavior.innerRange = 60.0f;
		behavior.outerRange = 90.0f;
		behavior.outerRangeBuildings = 140.0f;
		behavior.delayUntilIdle = 2 * LOGICFRAMES_PER_SECOND;
		behavior.delayRandomActivateMin = 2 * LOGICFRAMES_PER_SECOND;
		behavior.delayRandomActivateMax = 3 * LOGICFRAMES_PER_SECOND;
	}
	ini->initFromINI(&behavior, fields);
	*static_cast<MeleeBehavior*>(store) = std::move(behavior);
}

void AODHordeContainModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "FrequencyScale", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_frequencyScale) },
		{ "FrequencyRandomness", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_frequencyRandomness) },
		{ "AmplitudeScale", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_amplitudeScale) },
		{ "AmplitudeRandomness", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_amplitudeRandomness) },
		{ "StillAmplitude", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_stillAmplitude) },
		{ "FrequencyScaleZ", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_frequencyScaleZ) },
		{ "FrequencyRandomnessZ", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_frequencyRandomnessZ) },
		{ "AmplitudeScaleZ", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_amplitudeScaleZ) },
		{ "AmplitudeRandomnessZ", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_amplitudeRandomnessZ) },
		{ "StillAmplitudeZ", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_stillAmplitudeZ) },
		{ "OathFulfilledZFactor", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_oathFulfilledZFactor) },
		{ "LargeUnitHeightFactor", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_largeUnitHeightFactor) },
		{ "LargeUnitMinHeight", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_largeUnitMinHeight) },
		{ "LargeUnitMaxHeight", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_largeUnitMaxHeight) },
		{ "LargeUnitTimeout", INI::parseDurationUnsignedInt, nullptr, offsetof(AODHordeContainModuleData, m_largeUnitTimeout) },
		{ "LargeUnitTailOff", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_largeUnitTailOff) },
		{ "ScatterSpeedFactor", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_scatterSpeedFactor) },
		{ "ScatterRandomness", INI::parseReal, nullptr, offsetof(AODHordeContainModuleData, m_scatterRandomness) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
	HordeContainModuleData::buildFieldParse(p);
}

HorseHordeContain::~HorseHordeContain() = default;
void HorseHordeContain::crc(Xfer* xfer) { HordeContain::crc(xfer); }
void HorseHordeContain::xfer(Xfer* xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	m_legacySnapshot = version == 1;
	if (m_legacySnapshot)
		ObjectModule::xfer(xfer);
	else
		HordeContain::xfer(xfer);
}

void HorseHordeContain::loadPostProcess()
{
	if (m_legacySnapshot)
		m_payloadCreated = TRUE;
	HordeContain::loadPostProcess();
}

Bool HorseHordeContain::isHeadingAligned(Real heading) const
{
	for (const Object* member : getContainList())
	{
		if (member->isEffectivelyDead())
			continue;
		if (!HordeLayout::isRiderHeadingAligned(stdAngleDiff(heading, member->getOrientation())))
			return FALSE;
	}
	return TRUE;
}

AODHordeContain::~AODHordeContain() = default;

void AODHordeContain::crc(Xfer* xfer)
{
	HordeContain::crc(xfer);
	xferRetailBlocks(xfer, TRUE);
}

void AODHordeContain::xfer(Xfer* xfer)
{
	const XferVersion currentVersion = 3;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	m_legacySnapshot = version == 1;
	if (m_legacySnapshot)
		ObjectModule::xfer(xfer);
	else
		HordeContain::xfer(xfer);
	xferRetailBlocks(xfer, version >= 3);
}

void AODHordeContain::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	RetailSaveBlocks::transferSection<Xfer>(xfer, loading, present, {
		{"aod-state", [this, loading](Xfer* block) {
			block->xferBool(&m_aodInitialized);
			UnsignedInt count = static_cast<UnsignedInt>(m_slotParams.size());
			block->xferUnsignedInt(&count);
			if (loading)
				m_slotParams.resize(count);
			for (SlotWobbleParams& p : m_slotParams)
			{
				block->xferReal(&p.freqPhase);
				block->xferReal(&p.ampRand);
				block->xferReal(&p.freqRand);
				block->xferReal(&p.freqPhaseZ);
				block->xferReal(&p.ampRandZ);
				block->xferReal(&p.freqRandZ);
			}
			count = static_cast<UnsignedInt>(m_trail.size());
			block->xferUnsignedInt(&count);
			if (loading)
				m_trail.resize(count);
			for (TrailNode& node : m_trail)
			{
				block->xferCoord3D(&node.pos);
				block->xferReal(&node.orientation);
			}
			count = static_cast<UnsignedInt>(m_lanes.size());
			block->xferUnsignedInt(&count);
			if (loading)
				m_lanes.resize(count);
			for (RankLane& lane : m_lanes)
			{
				block->xferReal(&lane.rankX);
				block->xferReal(&lane.orientation);
				block->xferCoord3D(&lane.pos);
				block->xferBool(&lane.active);
			}
			block->xferCoord3D(&m_lastTrailPushPos);
			block->xferObjectID(&m_largeUnitID);
			block->xferUnsignedInt(&m_largeUnitStartFrame);
			block->xferCoord3D(&m_largeUnitPos);
			block->xferReal(&m_largeUnitWidth);
			block->xferReal(&m_largeUnitHeight);
			block->xferReal(&m_oathFulfilledProgress);
			block->xferUnsignedInt(&m_lastAodUpdateFrame);
		}, [this] {
			m_aodInitialized = FALSE;
			m_slotParams.clear();
			m_trail.clear();
			m_lanes.clear();
			m_lastTrailPushPos.zero();
			m_largeUnitID = INVALID_ID;
			m_largeUnitStartFrame = 0;
			m_largeUnitPos.zero();
			m_largeUnitWidth = 0.0f;
			m_largeUnitHeight = 0.0f;
			m_oathFulfilledProgress = 0.0f;
			m_lastAodUpdateFrame = 0;
		}}
	});
}

void AODHordeContain::loadPostProcess()
{
	if (m_legacySnapshot)
		m_payloadCreated = TRUE;
	HordeContain::loadPostProcess();
}

void AODHordeContain::createPayload()
{
	HordeContain::createPayload();
	ensureAodInitialized();
}

void AODHordeContain::ensureAodInitialized()
{
	if (m_aodInitialized || !m_payloadCreated || m_initialPayloadPending)
		return;
	const Object* anchor = getObject();
	if (!anchor)
		return;
	const auto* d = getAODHordeContainModuleData();
	const auto& slots = d->m_layout.slots();
	const Real twoPi = 2.0f * PI;
	auto drawRand = [](Real a, Real b) {
		const Real lo = std::min(a, b);
		const Real hi = std::max(a, b);
		return GameLogicRandomValueReal(lo, hi);
	};

	m_slotParams.resize(slots.size());
	for (SlotWobbleParams& p : m_slotParams)
	{
		p.ampRand = drawRand(1.0f - d->m_amplitudeRandomness, 1.0f + d->m_amplitudeRandomness);
		p.freqPhase = drawRand(0.0f, twoPi * d->m_frequencyRandomness);
		p.freqRand = drawRand(1.0f - d->m_frequencyRandomness, 1.0f + d->m_frequencyRandomness);
		p.ampRandZ = drawRand(1.0f - d->m_amplitudeRandomnessZ, 1.0f + d->m_amplitudeRandomnessZ);
		p.freqPhaseZ = drawRand(0.0f, twoPi * d->m_frequencyRandomnessZ);
		p.freqRandZ = drawRand(1.0f - d->m_frequencyRandomnessZ, 1.0f + d->m_frequencyRandomnessZ);
	}

	const Coord3D anchorPos = *anchor->getPosition();
	const Real anchorAngle = anchor->getOrientation();
	const Real cosAngle = Cos(anchorAngle);
	const Real sinAngle = Sin(anchorAngle);
	m_lanes.clear();
	Real leadRankX = 0.0f;
	for (const auto& slot : slots)
	{
		const Real rx = slot.position.x;
		const Bool exists = std::any_of(m_lanes.begin(), m_lanes.end(), [rx](const RankLane& lane) {
			return lane.rankX == rx;
		});
		if (exists || m_lanes.size() >= 20)
			continue;
		if (m_lanes.empty())
			leadRankX = rx;
		const HordePoint rotated = HordeLayout::rotate(HordePoint{rx - leadRankX, 0.0f}, cosAngle, sinAngle);
		RankLane lane;
		lane.rankX = rx;
		lane.orientation = anchorAngle;
		lane.pos.set(anchorPos.x + rotated.x, anchorPos.y + rotated.y, anchorPos.z);
		lane.active = TRUE;
		m_lanes.push_back(lane);
	}

	m_trail.clear();
	for (std::size_t i = m_lanes.size(); i > 0; --i)
		pushTrailNode(m_lanes[i - 1].pos, m_lanes[i - 1].orientation);
	if (m_trail.empty())
		pushTrailNode(anchorPos, anchorAngle);
	m_lastTrailPushPos = anchorPos;
	m_aodInitialized = TRUE;
}

void AODHordeContain::pushTrailNode(const Coord3D& pos, Real orientation)
{
	constexpr std::size_t MAX_TRAIL_NODES = 60;
	if (m_trail.size() < MAX_TRAIL_NODES)
		m_trail.resize(m_trail.size() + 1);
	for (std::size_t i = m_trail.size() - 1; i > 0; --i)
		m_trail[i] = m_trail[i - 1];
	m_trail[0] = TrailNode{pos, orientation};
}

void AODHordeContain::updateTrailLanes()
{
	const Object* anchor = getObject();
	if (!anchor || m_lanes.empty())
		return;
	const Coord3D anchorPos = *anchor->getPosition();
	const Real anchorAngle = anchor->getOrientation();
	const AIUpdateInterface* ai = anchor->getAI();
	const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
	const Real perFrameMaxSpeed = loco
		? loco->getMaxSpeedForCondition(anchor->getBodyModule()->getDamageState(), anchor)
		: (100.0f / static_cast<Real>(LOGICFRAMES_PER_SECOND));
	const Real pushThreshold = std::max(2.0f, perFrameMaxSpeed * (static_cast<Real>(LOGICFRAMES_PER_SECOND) / 5.0f) * 0.8f);
	const Coord3D sinceLast{
		anchorPos.x - m_lastTrailPushPos.x,
		anchorPos.y - m_lastTrailPushPos.y,
		anchorPos.z - m_lastTrailPushPos.z
	};
	if (sinceLast.length() > pushThreshold)
	{
		pushTrailNode(anchorPos, anchorAngle);
		m_lastTrailPushPos = anchorPos;
	}

	TrailNode effectiveHead{anchorPos, anchorAngle};
	const Bool hasHeadDelta = std::fabs(anchorPos.x - (m_trail.empty() ? anchorPos.x : m_trail[0].pos.x)) > 1e-4f ||
		std::fabs(anchorPos.y - (m_trail.empty() ? anchorPos.y : m_trail[0].pos.y)) > 1e-4f;
	const std::size_t nodeCount = m_trail.size() + (hasHeadDelta ? 1 : 0);
	auto nodeAt = [&](std::size_t idx) -> const TrailNode& {
		if (hasHeadDelta)
			return idx == 0 ? effectiveHead : m_trail[idx - 1];
		return m_trail[idx];
	};
	if (nodeCount == 0)
		return;

	const Real leadRankX = m_lanes[0].rankX;
	const Real maxYawStep = (PI / 18.0f) * (5.0f / static_cast<Real>(LOGICFRAMES_PER_SECOND));
	Real accDist = 0.0f;
	std::size_t seg = 0;
	Real dirX = -1.0f;
	Real dirY = 0.0f;
	for (RankLane& lane : m_lanes)
	{
		Real rem = (leadRankX - lane.rankX) - accDist;
		Real segLen = 999999.0f;
		while (true)
		{
			if (seg + 1 < nodeCount)
			{
				const TrailNode& a = nodeAt(seg);
				const TrailNode& b = nodeAt(seg + 1);
				const Real dx = b.pos.x - a.pos.x;
				const Real dy = b.pos.y - a.pos.y;
				segLen = WWMath::SqrtfOrigin(dx * dx + dy * dy);
				if (segLen > 1e-5f)
				{
					dirX = dx / segLen;
					dirY = dy / segLen;
				}
				else
				{
					dirX = -Cos(a.orientation);
					dirY = -Sin(a.orientation);
				}
			}
			else
			{
				segLen = 999999.0f;
			}
			if (rem < segLen)
				break;
			++seg;
			rem -= segLen;
			accDist += segLen;
		}
		const TrailNode& segStart = nodeAt(seg);
		lane.pos.set(segStart.pos.x + dirX * rem, segStart.pos.y + dirY * rem, segStart.pos.z);

		Real targetAngle = segStart.orientation;
		if (seg + 1 < nodeCount && segLen > 1e-5f)
		{
			const Real frac = std::clamp(rem / segLen, 0.0f, 1.0f);
			targetAngle = normalizeAngle(segStart.orientation + stdAngleDiff(nodeAt(seg + 1).orientation, segStart.orientation) * frac);
		}
		const Real diff = stdAngleDiff(targetAngle, lane.orientation);
		if (diff > maxYawStep)
			lane.orientation = normalizeAngle(lane.orientation + maxYawStep);
		else if (diff < -maxYawStep)
			lane.orientation = normalizeAngle(lane.orientation - maxYawStep);
		else
			lane.orientation = targetAngle;
	}
}

void AODHordeContain::refreshLargeUnit()
{
	const Object* other = m_largeUnitID != INVALID_ID ? TheGameLogic->findObjectByID(m_largeUnitID) : nullptr;
	if (!other)
		return;
	m_largeUnitPos = *other->getPosition();
	m_largeUnitWidth = 17.0f;
	m_largeUnitHeight = other->getGeometryInfo().getMaxHeightAbovePosition();
}

void AODHordeContain::notifyLargeUnit(const Object* other)
{
	if (!other || other->isDestroyed())
		return;
	if (other->getTemplate()->getRotWKObjectData().deadCollideSize != 2)
		return;
	if (other->getID() != m_largeUnitID)
	{
		m_largeUnitID = other->getID();
		refreshLargeUnit();
		m_largeUnitStartFrame = TheGameLogic->getFrame();
	}
}

Bool AODHordeContain::isAodFormation() const
{
	return m_aodInitialized && !isAlternateFormation();
}

Bool AODHordeContain::getFormationGoal(const Object* member, FormationGoal& goal) const
{
	if (isAodFormation() && !m_backingMoves.contains(member->getID()))
		return FALSE;
	return HordeContain::getFormationGoal(member, goal);
}

Coord3D AODHordeContain::getMemberPosition(ObjectID id, Bool followLeader) const
{
	if (isAodFormation())
	{
		const Int slot = getMemberSlot(id);
		if (slot >= 0)
		{
			Real laneOrientation = 0.0f;
			return computeTargetPosition(id, slot, laneOrientation);
		}
	}
	return HordeContain::getMemberPosition(id, followLeader);
}

Coord3D AODHordeContain::computeTargetPosition(ObjectID id, Int slot, Real& outOrientation) const
{
	const Object* anchor = getObject();
	const auto* d = getAODHordeContainModuleData();
	const auto& slots = d->m_layout.slots();
	const Real slotX = slots[slot].position.x;
	const Real slotY = slots[slot].position.y;
	std::size_t laneIdx = 0;
	if (!m_lanes.empty())
	{
		for (std::size_t i = m_lanes.size() - 1; i > 0; --i)
		{
			if (m_lanes[i].rankX == slotX)
			{
				laneIdx = i;
				break;
			}
		}
		if (m_lanes[laneIdx].rankX != slotX && m_lanes[0].rankX == slotX)
			laneIdx = 0;
	}
	const Real laneAngle = m_lanes.empty() ? anchor->getOrientation() : m_lanes[laneIdx].orientation;
	outOrientation = laneAngle;
	Coord3D target = m_lanes.empty() ? *anchor->getPosition() : m_lanes[laneIdx].pos;
	Real x = target.x - Sin(laneAngle) * slotY;
	Real y = target.y + Cos(laneAngle) * slotY;
	Real z = target.z;

	if (!m_payloadCreated || static_cast<std::size_t>(slot) >= m_slotParams.size())
		return Coord3D{x, y, z};

	const AIUpdateInterface* anchorAI = anchor->getAI();
	const Locomotor* loco = anchorAI ? anchorAI->getCurLocomotor() : nullptr;
	Real speedRatio = 0.0f;
	if (loco)
	{
		const Real maxSpd = loco->getMaxSpeedForCondition(anchor->getBodyModule()->getDamageState(), anchor);
		if (maxSpd > 0.0f)
			speedRatio = std::clamp(loco->getRetailScalarSpeed() / maxSpd, 0.0f, 1.0f);
	}

	const Real retailTime = static_cast<Real>(TheGameLogic->getFrame()) * (5.0f / static_cast<Real>(LOGICFRAMES_PER_SECOND));
	const SlotWobbleParams& p = m_slotParams[slot];
	const Real still = std::clamp(d->m_stillAmplitude, 0.0f, 1.0f);
	const Real latBlend = (1.0f - still) * speedRatio + still;
	const Real latOffset = latBlend * d->m_amplitudeScale *
		Sin(retailTime * d->m_frequencyScale * p.freqRand + p.freqPhase) * p.ampRand;
	Real dx = -Sin(laneAngle) * latOffset;
	Real dy = Cos(laneAngle) * latOffset;

	const Real stillZ = std::clamp(d->m_stillAmplitudeZ, 0.0f, 1.0f);
	const Real zBlend = (1.0f - stillZ) * speedRatio + stillZ;
	const Real zOffset = zBlend * d->m_amplitudeScaleZ *
		(Sin(retailTime * d->m_frequencyScaleZ * p.freqRandZ + p.freqPhaseZ) * p.ampRandZ + 0.95f);

	const Bool oathFulfilled = anchor->getLogicModelConditions().test(MODELCONDITION_OATH_FULLFILLED);
	if (oathFulfilled)
	{
		const Real anchorYaw = anchor->getOrientation();
		const HordePoint rotated = HordeLayout::rotate(slots[slot].position, Cos(anchorYaw), Sin(anchorYaw));
		const Real len = WWMath::SqrtfOrigin(rotated.x * rotated.x + rotated.y * rotated.y);
		if (len > 1e-5f)
		{
			const Real scatterDist = (static_cast<Real>(slot % 5) * d->m_scatterRandomness * 0.25f + d->m_scatterSpeedFactor) *
				m_oathFulfilledProgress;
			dx += (rotated.x / len) * scatterDist;
			dy += (rotated.y / len) * scatterDist;
		}
	}

	x += dx;
	y += dy;
	const Real ground = TheTerrainLogic ? TheTerrainLogic->getLayerHeight(x, y, anchor->getLayer()) : 0.0f;
	z = ground + zOffset;

	if (m_largeUnitID != INVALID_ID && d->m_largeUnitTimeout > 0)
	{
		const UnsignedInt elapsed = TheGameLogic->getFrame() - m_largeUnitStartFrame;
		if (elapsed < d->m_largeUnitTimeout)
		{
			const Real height = std::clamp(d->m_largeUnitHeightFactor * m_largeUnitHeight,
				d->m_largeUnitMinHeight, d->m_largeUnitMaxHeight);
			const UnsignedInt half = d->m_largeUnitTimeout >> 1;
			Real timeFactor = 1.0f;
			if (half > 0 && elapsed > half)
				timeFactor = 1.0f - static_cast<Real>(elapsed - half) / static_cast<Real>(half);
			const Coord3D& anchorDir = *anchor->getUnitDirectionVector2D();
			const Real relX = x - m_largeUnitPos.x;
			const Real relY = y - m_largeUnitPos.y;
			const Real along = std::fabs(relX * anchorDir.x + relY * anchorDir.y);
			const Real perp = std::max(0.0f, std::fabs(-relX * anchorDir.y + relY * anchorDir.x) - m_largeUnitWidth);
			const Real dist = along + perp;
			const Real maxDist = d->m_largeUnitTailOff * height;
			if (maxDist > 0.0f && dist < maxDist)
			{
				const Real u = dist / maxDist;
				const Real curve = 1.0f - ((1.0f - u) * u * u + WWMath::SqrtfOrigin(u) * u);
				z += curve * height * timeFactor;
			}
		}
	}

	if (oathFulfilled)
	{
		z += (static_cast<Real>((slot + 2) % 5) * d->m_scatterRandomness * 0.25f + d->m_scatterSpeedFactor) *
			d->m_oathFulfilledZFactor * m_oathFulfilledProgress;
	}
	return Coord3D{x, y, z};
}

void AODHordeContain::moveAodMember(Object* member, const Coord3D& targetPos, Real laneOrientation)
{
	if (!member || member->isEffectivelyDead())
		return;
	if (member->getLogicModelConditions().test(MODELCONDITION_JUST_BUILT))
		return;
	AIUpdateInterface* ai = member->getAI();
	if (ai && ai->isAttacking())
		return;

	Real maxStep = 9999.0f;
	Real maxTurn = PI;
	if (const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr)
	{
		const BodyDamageType damage = member->getBodyModule()->getDamageState();
		maxStep = loco->getMaxSpeedForCondition(damage, member) * 1.25f;
		maxTurn = loco->getMaxTurnRate(damage);
	}

	const Object* anchor = getObject();
	if (anchor->testStatus(OBJECT_STATUS_IS_ATTACKING))
	{
		member->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_ATTACKING));
		const Real anchorYaw = anchor->getOrientation();
		const Int slot = getMemberSlot(member->getID());
		if (slot >= 0)
		{
			const HordePoint& pt = getAODHordeContainModuleData()->m_layout.slots()[slot].position;
			const HordePoint rotated = HordeLayout::rotate(pt, Cos(anchorYaw), Sin(anchorYaw));
			if (rotated.x != 0.0f || rotated.y != 0.0f)
			{
				const Real desiredAngle = WWMath::Atan2(rotated.y, rotated.x);
				const Real diff = std::clamp(stdAngleDiff(desiredAngle, member->getOrientation()), -maxTurn, maxTurn);
				laneOrientation = normalizeAngle(member->getOrientation() + diff);
			}
		}
	}
	else
	{
		member->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_IS_ATTACKING));
	}

	const Coord3D prevPos = *member->getPosition();
	Coord3D nextPos = targetPos;
	const Real dx = targetPos.x - prevPos.x;
	const Real dy = targetPos.y - prevPos.y;
	const Real dz = targetPos.z - prevPos.z;
	const Real dist = WWMath::SqrtfOrigin(dx * dx + dy * dy + dz * dz);
	if (dist > maxStep && dist > 1e-5f)
	{
		const Real scale = maxStep / dist;
		nextPos.set(prevPos.x + dx * scale, prevPos.y + dy * scale, prevPos.z + dz * scale);
	}
	member->setPosition(&nextPos);
	member->setOrientation(laneOrientation);
	if (PhysicsBehavior* physics = member->getPhysics())
	{
		physics->setAllowToFall(FALSE);
		physics->setFlightPathVelocity(Coord3D{nextPos.x - prevPos.x, nextPos.y - prevPos.y, nextPos.z - prevPos.z});
	}
}

Bool AODHordeContain::updateAodFormation()
{
	ensureAodInitialized();
	if (!m_aodInitialized || isAlternateFormation())
		return FALSE;
	const Object* anchor = getObject();
	if (!anchor || anchor->isEffectivelyDead() || anchor->getContainedBy())
		return FALSE;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_lastAodUpdateFrame == now)
		return TRUE;
	m_lastAodUpdateFrame = now;

	const auto* d = getAODHordeContainModuleData();
	if (m_largeUnitID != INVALID_ID && (d->m_largeUnitTimeout == 0 || now - m_largeUnitStartFrame >= d->m_largeUnitTimeout))
		m_largeUnitID = INVALID_ID;

	updateTrailLanes();

	if (anchor->getLogicModelConditions().test(MODELCONDITION_OATH_FULLFILLED))
	{
		const AIUpdateInterface* ai = anchor->getAI();
		const Locomotor* loco = ai ? ai->getCurLocomotor() : nullptr;
		const Real speedPerFrame = loco
			? loco->getMaxSpeedForCondition(anchor->getBodyModule()->getDamageState(), anchor)
			: (100.0f / static_cast<Real>(LOGICFRAMES_PER_SECOND));
		m_oathFulfilledProgress += speedPerFrame;
	}

	for (Object* member : getContainList())
	{
		if (member->isEffectivelyDead())
			continue;
		const Int slot = getMemberSlot(member->getID());
		if (slot < 0)
			continue;
		Real laneOrientation = anchor->getOrientation();
		const Coord3D targetPos = computeTargetPosition(member->getID(), slot, laneOrientation);
		moveAodMember(member, targetPos, laneOrientation);
	}
	return TRUE;
}

UpdateSleepTime AODHordeContain::update()
{
	const UpdateSleepTime sleep = HordeContain::update();
	if (!getObject()->isEffectivelyDead())
		updateAodFormation();
	return sleep;
}

HordeContain::HordeContain( Thing *thing, const ModuleData *moduleData ) : TransportContain( thing, moduleData )
{
	m_payloadCreated = FALSE;
}

HordeContain::~HordeContain()
{
}

Bool HordeContain::isValidContainerFor( const Object* rider, Bool checkCapacity ) const
{
	if (rider == nullptr || rider == getObject())
		return FALSE;
	if (rider->getControllingPlayer() != getObject()->getControllingPlayer())
		return FALSE;
	if (!OpenContain::isValidContainerFor(rider, checkCapacity))
		return FALSE;
	if (checkCapacity && static_cast<Int>(getContainCount()) - (getBannerCarrier() ? 1 : 0) >= getContainMax())
		return FALSE;

	const SpecialPowerObjectFilter& filter = getHordeContainModuleData()->m_passengerFilter;
	const auto matchesRider = [rider](const AsciiString& name)
	{
		return stricmp(rider->getTemplate()->getName().str(), name.str()) == 0;
	};
	if (rider->isAnyKindOf(filter.m_excludeKinds) ||
		std::any_of(filter.m_excludeObjects.begin(), filter.m_excludeObjects.end(), matchesRider))
		return FALSE;
	if (filter.m_includeKinds.any() || !filter.m_includeObjects.empty())
		return rider->isAnyKindOf(filter.m_includeKinds) ||
			std::any_of(filter.m_includeObjects.begin(), filter.m_includeObjects.end(), matchesRider);
	return (filter.m_rules & SpecialPowerObjectFilter::RULE_NONE) == 0;
}

void HordeContain::onObjectCreated()
{
	TransportContain::onObjectCreated();
	if (getHordeContainModuleData()->m_alternateFormation.isNotEmpty())
		updateFormationModelConditions(getObject());
}

void HordeContain::onDrawableBoundToObject()
{
	if (getObject()->getDrawable() && getHordeContainModuleData()->m_alternateFormation.isNotEmpty())
		updateFormationModelConditions(getObject());
}

static std::vector<HordeObstacle> initialHordeObstacles(const Object& horde, const HordeLayout& layout)
{
	const auto excluded = [](const ThingTemplate& type)
	{
		return type.isKindOf(KINDOF_CAVALRY) || type.isKindOf(KINDOF_AIRCRAFT) ||
			type.isKindOf(KINDOF_ARCHER) || type.isKindOf(KINDOF_MONSTER);
	};
	if (horde.getLayer() != LAYER_GROUND || excluded(*horde.getTemplate()))
		return {};
	for (const auto& payload : layout.payloads())
	{
		const auto* type = TheThingFactory->findTemplate(payload.name.c_str());
		if (!type || !type->isKindOf(KINDOF_INFANTRY) || excluded(*type))
			return {};
	}

	std::vector<HordeObstacle> obstacles;
	std::vector<GeometryUpgrade::CollisionPart> parts;
	for (const Object* obj = TheGameLogic->getFirstObject(); obj; obj = obj->getNextObject())
	{
		if (!obj->isKindOf(KINDOF_STRUCTURE) || obj->isEffectivelyDead())
			continue;
		parts.clear();
		if (!GeometryUpgrade::collectCollisionParts(*obj, parts, TRUE))
			parts.push_back({&obj->getGeometryInfo(), *obj->getPosition()});
		for (const auto& part : parts)
		{
			const auto& shape = *part.shape;
			if (shape.getGeomType() != GEOMETRY_BOX && shape.getGeomType() != GEOMETRY_CYLINDER)
				continue;
			obstacles.push_back({{part.position.x, part.position.y}, shape.getMajorRadius(),
				shape.getGeomType() == GEOMETRY_BOX ? shape.getMinorRadius() : 0.0f,
				WWMath::CosTrig(obj->getOrientation()), WWMath::SinTrig(obj->getOrientation())});
		}
	}
	return obstacles;
}

static bool hasUnknownPayload(const HordeLayout& layout)
{
	for (const auto& payload : layout.payloads())
		if (!TheThingFactory->findTemplate(payload.name.c_str(), FALSE))
			return true;
	return false;
}

void HordeContain::createPayload()
{
	const HordeContainModuleData* data = getHordeContainModuleData();
	const HordeLayout& layout = data->m_layout;
	Object* horde = getObject();
	RotwkModifierModules::applyHordeFormationModifiers( horde );
	if (hasUnknownPayload(layout))
	{
		m_payloadCreated = TRUE;
		m_payloadFrame = TheGameLogic->getFrame();
		return;
	}
	const Int availableSlots = std::max(0, getContainMax()) - static_cast<Int>(getContainCount());
	const auto obstacles = initialHordeObstacles(*horde, layout);

	enableLoadSounds( FALSE );
	for (const HordeMemberSlot& entry : layout.initialMembers(availableSlots))
	{
		const HordePayload& payload = layout.payloads()[entry.payload];
		const ThingTemplate* memberTemplate = TheThingFactory->findTemplate( payload.name.c_str() );
		if (memberTemplate == nullptr)
		{
			DEBUG_CRASH(( "HordeContain: '%s' has an unknown payload '%s'", horde->getTemplate()->getName().str(), payload.name.c_str() ));
			continue;
		}
		Object* member = TheThingFactory->newObject( memberTemplate, horde->getTeam() );
		OpenContain::addToContain(member, FALSE);
		GrantUpgradeCreate::completeInstantBuild(*member);
		Coord3D position = getMemberPosition(member->getID(), FALSE);
		const Coord3D& center = *horde->getPosition();
		const int steps = initialHordeSteps({center.x, center.y}, {position.x, position.y}, obstacles);
		if (steps < 16)
		{
			position.x = center.x + (position.x - center.x) * (steps / 16.0f);
			position.y = center.y + (position.y - center.y) * (steps / 16.0f);
			if (TheTerrainLogic)
				position.z = TheTerrainLogic->getLayerHeight(position.x, position.y, horde->getLayer());
		}
		member->setPosition(&position);
		member->setOrientation(horde->getOrientation());
	}
	enableLoadSounds( TRUE );
	closeOverflowingRanks();

	m_payloadCreated = TRUE;
	m_payloadFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	onRankAdvanced(horde->getExperienceTracker()->getRank());
	if (horde->getDrawable())
		for (Object* member : getContainList())
			if (member->getDrawable())
				TheGameLogic->inheritDrawableOclFadeIn(member->getID(), horde->getID());
}

void HordeContain::closeOverflowingRanks()
{
	std::vector<bool> occupied(m_slotMembers.size(), false);
	for (std::size_t slot = 0; slot < m_slotMembers.size(); ++slot)
		occupied[slot] = m_slotMembers[slot] != INVALID_ID;
	const auto moves = getActiveFormation()->m_layout.overflowMoves(occupied, getContainMax());
	if (moves.empty())
		return;
	for (const auto& [from, to] : moves)
	{
		std::swap(m_slotMembers[from], m_slotMembers[to]);
		std::swap(m_slotOffsets[from], m_slotOffsets[to]);
	}
	rebuildMemberSlots();
	for (Object* member : getContainList())
		updateRankWeaponConditions(member);
}

void HordeContain::createDuePayload()
{
	if (!m_payloadCreated && !getObject()->isDestroyed())
		createPayload();
}

void HordeContain::suppressInitialPayload()
{
	RotwkModifierModules::applyHordeFormationModifiers(getObject());
	m_payloadCreated = TRUE;
	m_initialPayloadPending = TRUE;
}

void HordeContain::finishInitialPayload()
{
	m_initialPayloadPending = FALSE;
	m_payloadFrame = TheGameLogic ? TheGameLogic->getFrame() : 0;
	onRankAdvanced(getObject()->getExperienceTracker()->getRank());
}

Int HordeContain::getInitialPayloadCount() const
{
	const Int availableSlots = std::max(0, getContainMax()) - static_cast<Int>(getContainCount());
	return static_cast<Int>(getActiveFormation()->m_layout.initialMembers(availableSlots).size());
}

const ThingTemplate* HordeContain::getInitialPayloadTemplate(Int index) const
{
	if (index < 0)
		return nullptr;
	const HordeLayout& layout = getActiveFormation()->m_layout;
	const auto members = layout.initialMembers(std::max(0, getContainMax()));
	if (static_cast<std::size_t>(index) >= members.size())
		return nullptr;
	return TheThingFactory->findTemplate(layout.payloads()[members[index].payload].name.c_str());
}

void HordeContain::addProducedMember(Object* member)
{
	if (!member)
		return;
	enableLoadSounds(FALSE);
	OpenContain::addToContain(member, FALSE);
	enableLoadSounds(TRUE);
	if (member->getContainedBy() == getObject() && !isPendingMember(member->getID()))
		m_pendingMembers.push_back(member->getID());
}

Bool HordeContain::isPendingMember(ObjectID id) const
{
	return std::find(m_pendingMembers.begin(), m_pendingMembers.end(), id) != m_pendingMembers.end();
}

void HordeContain::admitPendingMember(ObjectID id)
{
	m_pendingMembers.erase(std::remove(m_pendingMembers.begin(), m_pendingMembers.end(), id), m_pendingMembers.end());
}

void HordeContain::admitPendingMembers()
{
	m_ordersReceived = TRUE;
	m_pendingMembers.clear();
}

void HordeContain::addToContainList( Object *rider )
{
	TransportContain::addToContainList( rider );
	assignMemberSlot( rider );
}

static Coord2D drawSlotOffset(const Coord2D& extent)
{
	return {extent.x > 0.0f ? GameLogicRandomValueReal(-extent.x, extent.x) : 0.0f,
		extent.y > 0.0f ? GameLogicRandomValueReal(-extent.y, extent.y) : 0.0f};
}

static std::string seatTypeOf(const HordeLayout& layout, const Object* member)
{
	const AsciiString born = member->getTemplate()->getName();
	return layout.seatType(born.str(), [&born](const std::string& payload)
	{
		const ThingTemplate* listed = TheThingFactory->findTemplate(payload.c_str(), FALSE);
		if (!listed)
			return false;
		const auto& variations = listed->getBuildVariations();
		return std::any_of(variations.begin(), variations.end(),
			[&born](const AsciiString& variation) { return variation.compareNoCase(born) == 0; });
	});
}

void HordeContain::assignMemberSlot( Object *rider )
{
	if (isBannerCarrier(rider) || getMemberSlot( rider->getID() ) >= 0)
		return;

	const HordeContainModuleData* formation = getActiveFormation();
	const HordeLayout& layout = formation->m_layout;
	m_hadMembers = TRUE;
	m_slotMembers.resize( layout.slots().size(), INVALID_ID );
	const Bool cavalry = getObject()->isKindOf(KINDOF_CAVALRY);
	const Bool loading = TheGameState && TheGameState->isInLoadGame();
	const auto previousSize = m_slotOffsets.size();
	m_slotOffsets.resize(layout.slots().size(), Coord2D{0.0f, 0.0f});
	if (!cavalry && !loading)
		for (std::size_t i = previousSize; i < m_slotOffsets.size(); ++i)
			m_slotOffsets[i] = drawSlotOffset(formation->m_randomOffset);
	std::vector<bool> occupied( m_slotMembers.size(), false );
	for (size_t index = 0; index < m_slotMembers.size(); ++index)
		occupied[index] = m_slotMembers[index] != INVALID_ID;
	const Int slot = layout.findSlot( seatTypeOf(layout, rider), occupied );
	if (slot >= 0)
	{
		m_slotMembers[slot] = rider->getID();
		m_memberSlots.emplace(rider->getID(), slot);
		if (cavalry && !loading)
			m_slotOffsets[slot] = drawSlotOffset(formation->m_randomOffset);
	}
}

void HordeContain::onContaining(Object* rider, Bool wasSelected)
{
	rider->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_HORDE_MEMBER));
	OpenContain::onContaining(rider, wasSelected);
	if( AttributeModifierHelper* helper = rider->getAttributeModifierHelper() )
		helper->refreshDerived();
	rider->setStatus( getHordeContainModuleData()->m_objectStatusOfContained );
	if (Object* outer = getObject()->getContainedBy())
	{
		if (ContainModuleInterface* outerContain = outer->getContain())
		{
			if (const OpenContain* outerOpen = outerContain->asOpenContain())
			{
				const ObjectStatusMaskType& outerStatus = outerOpen->getRetailOpenContainData()->m_objectStatusOfContained;
				if (outerStatus.any())
					rider->setStatus(outerStatus);
			}
			if (getObject()->isDisabledByType(DISABLED_HELD))
				rider->setDisabled(DISABLED_HELD);
			if (outerContain->isGarrisonable())
				rider->setWeaponBonusCondition(WEAPONBONUSCONDITION_GARRISONED);
			if (outerContain->isEnclosingContainerFor(getObject()))
			{
				TheGameLogic->setDrawableHidden(rider->getID(), TRUE);
				ThePartitionManager->unRegisterObject(rider);
				TheAI->pathfinder()->removeObjectFromPathfindMap(rider);
			}
			rider->setPosition(outer->getPosition());
		}
	}
	const Bool bannerCarrier = isBannerCarrier(rider);
	if (bannerCarrier)
	{
		m_replenishmentBanner = rider->getTemplate()->getName();
		m_bannerRespawnFrame = 0;
		m_unitSpawnFrame = 0;
		if (auto* banner = BannerCarrierUpdate::find(rider))
			banner->applyMorph(getBannerUnitType());
	}
	if (getHordeContainModuleData()->m_alternateFormation.isNotEmpty())
		updateFormationModelConditions(rider);
	WeaponSetFlags toggles;
	for (const WeaponSetType flag : { WEAPONSET_TOGGLE_1, WEAPONSET_TOGGLE_2, WEAPONSET_TOGGLE_3 })
		toggles.set(flag, getObject()->testWeaponSetFlag(flag));
	if (toggles.any())
		rider->setWeaponSetFlags(toggles, TRUE);
	updateRankWeaponConditions(rider);
	if (bannerCarrier && (!TheGameState || !TheGameState->isInLoadGame()))
		rider->getExperienceTracker()->setMinRetailRank(getObject()->getExperienceTracker()->getRank());
	const UpgradeMaskType hordeUpgrades = getObject()->getObjectCompletedUpgradeMask();
	if (hordeUpgrades.any() && TheUpgradeCenter)
	{
		for (const UpgradeTemplate* upgrade = TheUpgradeCenter->firstUpgradeTemplate(); upgrade; upgrade = upgrade->friend_getNext())
		{
			if (upgrade->getUpgradeType() == UPGRADE_TYPE_OBJECT &&
				hordeUpgrades.testForAny(upgrade->getUpgradeMask()) &&
				!rider->hasUpgrade(upgrade) &&
				(bannerCarrier || !ExperienceLevelStore::rankForUpgrade(getObject(), upgrade->getUpgradeName())))
				rider->giveUpgrade(upgrade);
		}
	}
}

Bool HordeContain::isPassengerAllowedToFire(ObjectID) const
{
	const Object* outer = getObject()->getContainedBy();
	return !outer || outer->getContain()->isPassengerAllowedToFire();
}

void HordeContain::onRemoving( Object *rider )
{
	if (isBannerCarrier(rider))
	{
		const auto* data = findBannerData(rider->getTemplate());
		const auto* formation = getHordeContainModuleData();
		if (rider->isEffectivelyDead() && formation->m_bannerCarrierDestroyHordeOnDeath)
			m_bannerRespawnFrame = TheGameLogic->getFrame();
		else if (rider->isEffectivelyDead() && data && data->m_diedRespawnTime)
			m_bannerRespawnFrame = TheGameLogic->getFrame() + data->m_diedRespawnTime;
		else
		{
			m_replenishmentBanner.clear();
			m_bannerRespawnFrame = 0;
		}
		m_unitSpawnFrame = 0;
		if (auto* banner = BannerCarrierUpdate::find(rider))
			banner->applyMorph(AsciiString());
	}
	m_pendingMembers.erase(std::remove(m_pendingMembers.begin(), m_pendingMembers.end(), rider->getID()), m_pendingMembers.end());
	const auto slot = m_memberSlots.find(rider->getID());
	if (slot != m_memberSlots.end())
	{
		m_slotMembers[slot->second] = INVALID_ID;
		m_memberSlots.erase(slot);
		for (Object* member : getContainList())
			if (!member->isEffectivelyDead())
				assignMemberSlot(member);
	}
	if (m_backingMoves.erase(rider->getID()))
	{
		rider->clearModelConditionState(MODELCONDITION_BACKING_UP);
		if (m_backingMoves.empty())
			m_backingSource = INVALID_ID;
	}
	m_amoebaHistory.erase(rider->getID());
	if (const auto pauseIt = m_amoebaIdle.find(rider->getID()); pauseIt != m_amoebaIdle.end())
	{
		if (pauseIt->second.idle)
		{
			const auto& flags = getActiveFormation()->m_meleeBehavior.idleModelConditions;
			if (flags.any())
				rider->clearModelConditionFlags(flags);
		}
		m_amoebaIdle.erase(pauseIt);
	}
	updateRankWeaponConditions(rider);
	if (rider->isKindOf(KINDOF_MACHINE) || rider->isKindOf(KINDOF_HERO) || rider->isKindOf(KINDOF_SIEGE_TOWER))
		rider->clearStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_HORDE_MEMBER));
	rider->setStatus( getHordeContainModuleData()->m_objectStatusOfContained, false );
	OpenContain::onRemoving( rider );
}

void HordeContain::onCapture( Player *oldOwner, Player *newOwner )
{
	if (newOwner == nullptr || oldOwner == newOwner)
		return;
	for (Object* member : getContainList())
		member->setTeam( newOwner->getDefaultTeam() );
}

Int HordeContain::getMemberSlot( ObjectID id ) const
{
	const auto slot = m_memberSlots.find(id);
	return slot == m_memberSlots.end() ? -1 : slot->second;
}

void HordeContain::rebuildMemberSlots()
{
	m_memberSlots.clear();
	for (std::size_t slot = 0; slot < m_slotMembers.size(); ++slot)
	{
		if (m_slotMembers[slot] != INVALID_ID)
			m_memberSlots.emplace(m_slotMembers[slot], static_cast<Int>(slot));
	}
}

void HordeContain::crc( Xfer *xfer )
{
	TransportContain::crc( xfer );
	xfer->xferBool(&m_hadMembers);
	Bool switched = m_formationOverride != nullptr;
	xfer->xferBool(&switched);
	for (size_t index = 0; index < m_slotMembers.size(); ++index)
	{
		xfer->xferObjectID(&m_slotMembers[index]);
		xfer->xferCoord2D(&m_slotOffsets[index]);
	}
	xfer->xferAsciiString(&m_replenishmentBanner);
	xfer->xferUnsignedInt(&m_bannerRespawnFrame);
	xfer->xferUnsignedInt(&m_unitSpawnFrame);
	xfer->xferUnsignedInt(&m_lastMeleeFrame);
	xfer->xferUnsignedInt(&m_lastMemberDamageFrame);
	xfer->xferUnsignedInt(&m_lastEnemyHitFrame);
	xferRetailFormationCombat(xfer);
	xferRetailBlocks(xfer, TRUE);
}

void HordeContain::xferRetailBlocks(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	RetailSaveBlocks::transferSection<Xfer>(xfer, loading, present, {
		{"initial-payload-pending", [this](Xfer* x) { x->xferBool(&m_initialPayloadPending); },
			[this] { m_initialPayloadPending = FALSE; }},
		{"orders-received", [this](Xfer* x) { x->xferBool(&m_ordersReceived); },
			[this] { m_ordersReceived = FALSE; }},
		{"pending-members", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_pendingMembers.size());
			x->xferUnsignedInt(&count);
			if (loading)
				m_pendingMembers.assign(count, INVALID_ID);
			for (ObjectID& id : m_pendingMembers)
				x->xferObjectID(&id);
		}, [this] { m_pendingMembers.clear(); }},
		{"amoeba-melee-target", [this](Xfer* x) { x->xferObjectID(&m_meleeTargetID); },
			[this] { m_meleeTargetID = INVALID_ID; }},
		{"amoeba-cell-history", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_amoebaHistory.size());
			x->xferUnsignedInt(&count);
			if (loading)
			{
				m_amoebaHistory.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					ObjectID id = INVALID_ID;
					UnsignedInt cells = 0;
					x->xferObjectID(&id);
					x->xferUnsignedInt(&cells);
					std::deque<HordeMelee::VisitedCell> list;
					for (UnsignedInt j = 0; j < cells; ++j)
					{
						HordeMelee::VisitedCell cell{ 0, 0, 0 };
						x->xferInt(&cell.x);
						x->xferInt(&cell.y);
						x->xferUnsignedInt(&cell.frame);
						list.push_back(cell);
					}
					m_amoebaHistory.emplace(id, std::move(list));
				}
			}
			else
			{
				for (auto& [id, list] : m_amoebaHistory)
				{
					ObjectID memberID = id;
					UnsignedInt cells = static_cast<UnsignedInt>(list.size());
					x->xferObjectID(&memberID);
					x->xferUnsignedInt(&cells);
					for (HordeMelee::VisitedCell& cell : list)
					{
						x->xferInt(&cell.x);
						x->xferInt(&cell.y);
						x->xferUnsignedInt(&cell.frame);
					}
				}
			}
		}, [this] { m_amoebaHistory.clear(); }},
		{"amoeba-idle-state", [this, loading](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_amoebaIdle.size());
			x->xferUnsignedInt(&count);
			if (loading)
			{
				m_amoebaIdle.clear();
				for (UnsignedInt i = 0; i < count; ++i)
				{
					ObjectID id = INVALID_ID;
					Bool idle = FALSE;
					UnsignedInt countdown = 0;
					Bool opening = FALSE;
					x->xferObjectID(&id);
					x->xferBool(&idle);
					x->xferUnsignedInt(&countdown);
					x->xferBool(&opening);
					m_amoebaIdle.emplace(id, HordeMelee::PauseSlot{idle != FALSE, countdown, opening != FALSE});
				}
			}
			else
			{
				for (auto& [id, slot] : m_amoebaIdle)
				{
					ObjectID memberID = id;
					Bool idle = slot.idle ? TRUE : FALSE;
					UnsignedInt countdown = slot.countdown;
					Bool opening = slot.opening ? TRUE : FALSE;
					x->xferObjectID(&memberID);
					x->xferBool(&idle);
					x->xferUnsignedInt(&countdown);
					x->xferBool(&opening);
				}
			}
		}, [this] { m_amoebaIdle.clear(); }},
		{"payload-frame", [this](Xfer* x) { x->xferUnsignedInt(&m_payloadFrame); },
			[this] { m_payloadFrame = 0; }},
		{"prev-anchor-pose", [this](Xfer* x) {
			x->xferCoord3D(&m_prevAnchorPos);
			x->xferReal(&m_prevAnchorOrientation);
			x->xferBool(&m_hasPrevAnchorPose);
			x->xferBool(&m_prevAnchorMoving);
		}, [this] {
			m_prevAnchorPos = {0.0f, 0.0f, 0.0f};
			m_prevAnchorOrientation = 0.0f;
			m_hasPrevAnchorPose = FALSE;
			m_prevAnchorMoving = FALSE;
		}}
	});
}

void HordeContain::xferRetailFormationCombat(Xfer* xfer, Bool includeBackingSource)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = static_cast<UnsignedInt>(m_flankHeadings.size());
	xfer->xferUnsignedInt(&count);
	if (loading)
		m_flankHeadings.resize(count);
	for (Real& heading : m_flankHeadings)
		xfer->xferReal(&heading);

	count = static_cast<UnsignedInt>(m_flankedUntil.size());
	xfer->xferUnsignedInt(&count);
	if (loading)
	{
		m_flankedUntil.clear();
		for (UnsignedInt index = 0; index < count; ++index)
		{
			ObjectID attacker = INVALID_ID;
			UnsignedInt until = 0;
			xfer->xferObjectID(&attacker);
			xfer->xferUnsignedInt(&until);
			m_flankedUntil.emplace(attacker, until);
		}
	}
	else
	{
		for (auto [attacker, until] : m_flankedUntil)
		{
			ObjectID id = attacker;
			xfer->xferObjectID(&id);
			xfer->xferUnsignedInt(&until);
		}
	}

	count = static_cast<UnsignedInt>(m_backingMoves.size());
	xfer->xferUnsignedInt(&count);
	if (loading)
	{
		m_backingMoves.clear();
		for (UnsignedInt index = 0; index < count; ++index)
		{
			ObjectID member = INVALID_ID;
			BackingMove move{};
			xfer->xferObjectID(&member);
			xfer->xferCoord3D(&move.goal);
			xfer->xferUnsignedInt(&move.start);
			xfer->xferUnsignedInt(&move.deadline);
			m_backingMoves.emplace(member, move);
		}
	}
	else
	{
		for (auto [member, move] : m_backingMoves)
		{
			ObjectID id = member;
			xfer->xferObjectID(&id);
			xfer->xferCoord3D(&move.goal);
			xfer->xferUnsignedInt(&move.start);
			xfer->xferUnsignedInt(&move.deadline);
		}
	}
	if (includeBackingSource)
		xfer->xferObjectID(&m_backingSource);
}

void HordeContain::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 8;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );

	TransportContain::xfer( xfer );

	xfer->xferSTLObjectIDVector( &m_slotMembers );
	m_slotOffsets.resize(m_slotMembers.size(), Coord2D{0.0f, 0.0f});
	if (version >= 2)
	{
		for (Coord2D& offset : m_slotOffsets)
			xfer->xferCoord2D(&offset);
		xfer->xferBool(&m_hadMembers);
	}
	else
		m_restoreHadMembers = TRUE;
	Bool switched = m_formationOverride != nullptr;
	if (version >= 3)
		xfer->xferBool(&switched);
	if (version >= 4)
	{
		xfer->xferAsciiString(&m_replenishmentBanner);
		xfer->xferUnsignedInt(&m_bannerRespawnFrame);
		xfer->xferUnsignedInt(&m_unitSpawnFrame);
		xfer->xferUnsignedInt(&m_lastMeleeFrame);
	}
	else if (xfer->getXferMode() == XFER_LOAD)
	{
		m_replenishmentBanner.clear();
		m_bannerRespawnFrame = 0;
		m_unitSpawnFrame = 0;
		m_lastMeleeFrame = 0;
	}
	if (version >= 5)
		xfer->xferUnsignedInt(&m_lastMemberDamageFrame);
	else if (xfer->getXferMode() == XFER_LOAD)
		m_lastMemberDamageFrame = 0;
	xfer->xferUnsignedInt(&m_lastEnemyHitFrame);
	if (version >= 6)
		xferRetailFormationCombat(xfer, version >= 7);
	xferRetailBlocks(xfer, version >= 8);
	if (xfer->getXferMode() == XFER_LOAD)
	{
		m_formationOverride = switched ? findAlternateFormation() : nullptr;
		m_restoreBaseFormation = switched && !m_formationOverride;
		const auto slotCount = getActiveFormation()->m_layout.slots().size();
		if (m_restoreBaseFormation || (!m_slotMembers.empty() && m_slotMembers.size() != slotCount))
		{
			m_slotMembers.assign(slotCount, INVALID_ID);
			m_slotOffsets.assign(slotCount, Coord2D{0.0f, 0.0f});
		}
		rebuildMemberSlots();
	}
}

void HordeContain::loadPostProcess()
{
	TransportContain::loadPostProcess();
	for (Object* member : getContainList())
		updateRankWeaponConditions(member);
	for (Object* member : getContainList())
		if (isBannerCarrier(member))
		{
			if (m_replenishmentBanner.isEmpty() && !member->isEffectivelyDead())
				m_replenishmentBanner = member->getTemplate()->getName();
			if (auto* banner = BannerCarrierUpdate::find(member))
				banner->applyMorph(getBannerUnitType());
		}
	if (m_restoreBaseFormation)
	{
		Object* horde = getObject();
		if (AttributeModifierHelper* helper = horde->getAttributeModifierHelper())
		{
			const auto owner = AttributeModifiers::ownerOf(horde, getModuleTagNameKey());
			std::vector<Int> formationLists;
			for (const AsciiString& name : getFormationModifiers())
				formationLists.push_back(AttributeModifiers::findList(name));

			std::vector<Int> staleLists;
			for (const auto& active : helper->getStack().active())
			{
				if (std::find(formationLists.begin(), formationLists.end(), active.list) == formationLists.end() &&
					std::any_of(active.holds.begin(), active.holds.end(),
						[owner](const auto& hold) { return hold.owner == owner; }))
					staleLists.push_back(active.list);
			}
			for (Int list : staleLists)
				helper->remove(list, owner);
			RotwkModifierModules::applyHordeFormationModifiers(horde);
		}
	}
	if (m_restoreBaseFormation || getHordeContainModuleData()->m_alternateFormation.isNotEmpty())
	{
		updateFormationModelConditions(getObject());
		for (Object* member : getContainList())
			updateFormationModelConditions(member);
	}
	m_restoreBaseFormation = FALSE;
	if (m_restoreHadMembers)
	{
		m_hadMembers = getContainCount() != 0;
		m_restoreHadMembers = FALSE;
	}
}

const HordeContain* HordeContain::get(const Object* object)
{
	const ContainModuleInterface* contain = object ? object->getContain() : nullptr;
	return contain && contain->isHordeContain() ? static_cast<const HordeContain*>(contain) : nullptr;
}

Bool HordeContain::isHordeMember(const Object* object)
{
	if (object->testStatus(OBJECT_STATUS_HORDE_MEMBER))
		return TRUE;
	const Object* producer = TheGameLogic->findObjectByID(object->getProducerID());
	return producer && producer->isKindOf(KINDOF_HORDE);
}

Object* HordeContain::getAnchor(Object* member)
{
	Object* anchor = member ? member->getContainedBy() : nullptr;
	return get(anchor) ? anchor : nullptr;
}

Bool HordeContain::isFlanked(const Object* victim, const Object* attacker, Bool record)
{
	if (!victim || !attacker)
		return FALSE;
	const Object* defender = get(victim) ? victim : victim->getContainedBy();
	const Object* source = get(attacker) ? attacker : attacker->getContainedBy();
	auto* contain = const_cast<HordeContain*>(get(defender));
	if (!contain || !get(source) || defender->getRelationship(source) != ENEMIES)
		return FALSE;

	const auto& data = *contain->getActiveFormation();
	if (data.m_frontAngle >= 360.0f)
		return FALSE;
	const UnsignedInt frame = TheGameLogic->getFrame();
	const ObjectID id = source->getID();
	const auto active = contain->m_flankedUntil.find(id);
	if (active != contain->m_flankedUntil.end() && frame < active->second)
		return TRUE;

	const Coord3D& origin = *defender->getPosition();
	const Coord3D& from = *source->getPosition();
	const Real dx = from.x - origin.x;
	const Real dy = from.y - origin.y;
	const Real length = WWMath::SqrtfOrigin(dx * dx + dy * dy);
	if (length <= 0.0f)
		return FALSE;
	const Real limit = length * Cos(std::max(0.0f, data.m_frontAngle) * PI / 360.0f);
	const auto outsideFront = [&](Real facing) {
		return dx * Cos(facing) + dy * Sin(facing) < limit;
	};
	const Bool flanked = outsideFront(defender->getOrientation()) ||
		std::any_of(contain->m_flankHeadings.begin(), contain->m_flankHeadings.end(), outsideFront);
	if (flanked && record && data.m_flankedDuration > 0)
		contain->m_flankedUntil[id] = frame + data.m_flankedDuration;
	return flanked;
}

void HordeContain::updateFlankState()
{
	const auto& data = *getActiveFormation();
	if (data.m_frontAngle >= 360.0f)
	{
		m_flankHeadings.clear();
		m_flankedUntil.clear();
		return;
	}
	if (data.m_flankedDelay > 0)
		m_flankHeadings.push_back(getObject()->getOrientation());
	while (m_flankHeadings.size() > data.m_flankedDelay)
		m_flankHeadings.pop_front();

	const UnsignedInt frame = TheGameLogic->getFrame();
	for (auto it = m_flankedUntil.begin(); it != m_flankedUntil.end(); )
	{
		if (frame >= it->second)
			it = m_flankedUntil.erase(it);
		else
			++it;
	}
}

Bool HordeContain::beginBacking(const Object* source, Bool uncontrollable)
{
	const auto& data = *getActiveFormation();
	const Real minDistance = std::max(0.0f, data.m_backUpMinDistance);
	const Real maxDistance = std::max(minDistance, data.m_backUpMaxDistance);
	if (maxDistance == 0.0f || !source)
		return FALSE;
	if (!m_backingMoves.empty())
		return TRUE;

	const UnsignedInt frame = TheGameLogic->getFrame();
	const UnsignedInt minDelay = data.m_backUpMinDelayTime;
	const UnsignedInt maxDelay = std::max(minDelay, data.m_backUpMaxDelayTime);
	for (Object* member : getContainList())
	{
		AIUpdateInterface* ai = member->getAI();
		if (!ai || !member->isMobile() || member->isEffectivelyDead() || !ai->isDoingGroundMovement())
			continue;
		const Bool guaranteed = uncontrollable || member->testStatus(OBJECT_STATUS_UNCONTROLLABLY_SCARED) ||
			getObject()->testStatus(OBJECT_STATUS_UNCONTROLLABLY_SCARED) || data.m_cowerRadius > 0.0f;
		if (!guaranteed && (data.m_backupPercentage <= 0.0f ||
			(data.m_backupPercentage < 1.0f && GameLogicRandomValueReal(0.0f, 1.0f) > data.m_backupPercentage)))
			continue;

		const Real distance = PATHFIND_CELL_SIZE_F * (minDistance == maxDistance ? minDistance :
			GameLogicRandomValueReal(minDistance, maxDistance));
		const UnsignedInt delay = minDelay == maxDelay ? minDelay : GameLogicRandomValue(minDelay, maxDelay);
		const Coord3D& position = *member->getPosition();
		const Coord3D& threat = *source->getPosition();
		const Real dx = position.x - threat.x;
		const Real dy = position.y - threat.y;
		const Real length = WWMath::SqrtfOrigin(dx * dx + dy * dy);
		if (length <= 0.0f || distance <= 0.0f)
			continue;
		const Real scale = distance / length;
		Coord3D goal{position.x + dx * scale, position.y + dy * scale, position.z};
		goal.z = TheTerrainLogic->getLayerHeight(goal.x, goal.y, member->getLayer());
		const UnsignedInt start = frame + delay;
		const Locomotor* locomotor = ai->getCurLocomotor();
		const Real speed = locomotor ? locomotor->getBackingUpSpeed() : 0.0f;
		if (!(speed > 0.0f))
			continue;
		const double maxDeadline = std::numeric_limits<UnsignedInt>::max();
		const double deadline = std::min(maxDeadline, static_cast<double>(start) + LOGICFRAMES_PER_SECOND + distance / speed);
		m_backingMoves.emplace(member->getID(), BackingMove{goal, start, static_cast<UnsignedInt>(deadline)});
	}
	if (!m_backingMoves.empty())
		m_backingSource = source->getID();
	return TRUE;
}

void HordeContain::endBacking()
{
	for (Object* member : getContainList())
		if (m_backingMoves.contains(member->getID()))
			member->clearModelConditionState(MODELCONDITION_BACKING_UP);
	m_backingMoves.clear();
	m_backingSource = INVALID_ID;
}

HordeContain::BackingPhase HordeContain::updateBacking(Object* member)
{
	const auto it = m_backingMoves.find(member->getID());
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (it == m_backingMoves.end() || frame < it->second.start)
		return BackingPhase::Available;

	FormationGoal goal;
	if (frame >= it->second.deadline || !getFormationGoal(member, goal) ||
		goal.error < 2.0f || !canSteerToFormationGoal(member, goal))
	{
		m_backingMoves.erase(it);
		if (m_backingMoves.empty())
			m_backingSource = INVALID_ID;
		member->clearModelConditionState(MODELCONDITION_BACKING_UP);
		return BackingPhase::Recovered;
	}

	AIUpdateInterface* ai = member->getAI();
	if (!ai->isIdle())
		ai->aiIdle(CMD_FROM_SCRIPT);
	member->setModelConditionState(MODELCONDITION_BACKING_UP);
	ai->wakeForFormation();
	return BackingPhase::Backing;
}

void HordeContain::applyWeaponDamage(Object* victim, DamageInfo& damage, Bool contactHit)
{
	Object* anchor = contactHit ? getAnchor(victim) : nullptr;
	const ObjectID anchorID = anchor ? anchor->getID() : INVALID_ID;
	victim->attemptDamage(&damage);
	if (anchorID != INVALID_ID && damage.out.m_actualDamageClipped > 0.0f)
		if (auto* horde = const_cast<HordeContain*>(get(TheGameLogic->findObjectByID(anchorID))))
			horde->m_lastMeleeFrame = TheGameLogic->getFrame();
}

Bool HordeContain::isBannerCarrier(const Object* member) const
{
	if (!member || !member->isKindOf(KINDOF_BANNER))
		return FALSE;
	const auto& carriers = getHordeContainModuleData()->m_bannerCarriersAllowed;
	const AsciiString name = member->getTemplate()->getName();
	return std::any_of(carriers.begin(), carriers.end(), [&name](const AsciiString& carrier) {
		return carrier.compareNoCase(name) == 0;
	});
}

const Object* HordeContain::getBannerCarrier() const
{
	for (const Object* member : getContainList())
		if (isBannerCarrier(member) && !member->isEffectivelyDead())
			return member;
	return nullptr;
}

void HordeContain::onRankAdvanced(Int rank, Bool feedback)
{
	const auto* data = getHordeContainModuleData();
	if (m_payloadCreated && getContainCount() > 0 && !m_bannerRespawnFrame &&
		rank > data->m_bannerCarrierMinLevel)
		addBannerCarrier(feedback);
}

Bool HordeContain::addBannerCarrier(Bool feedback)
{
	Object* anchor = getObject();
	if (anchor->isEffectivelyDead() || getBannerCarrier())
		return FALSE;
	if (!allowsBannerSpawn(anchor))
		return FALSE;
	const auto* data = getHordeContainModuleData();
	for (const AsciiString& name : data->m_bannerCarriersAllowed)
	{
		if (m_bannerRespawnFrame && name.compareNoCase(m_replenishmentBanner) != 0)
			continue;
		const ThingTemplate* type = TheThingFactory->findTemplate(name);
		if (!type || !type->isKindOf(KINDOF_BANNER))
			continue;
		Object* banner = TheThingFactory->newObject(type, anchor->getTeam());
		OpenContain::addToContain(banner, FALSE);
		if (banner->getContainedBy() != anchor)
		{
			TheGameLogic->destroyObject(banner);
			return FALSE;
		}
		const Coord3D point = *anchor->getPosition();
		banner->setPosition(&point);
		banner->setOrientation(anchor->getOrientation());
		if (feedback)
			if (const auto* update = BannerCarrierUpdate::find(banner))
				update->playMorphFX(anchor);
		return TRUE;
	}
	return FALSE;
}

void HordeContain::updateReplenishment()
{
	if (m_replenishmentBanner.isEmpty() || !m_payloadCreated || getContainCount() == 0)
		return;
	const auto* formation = getHordeContainModuleData();
	if (m_bannerRespawnFrame && formation->m_bannerCarrierDestroyHordeOnDeath)
	{
		m_bannerRespawnFrame = 0;
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_kill = TRUE;
		for (Int index = DEATH_CRUSHED; index < DEATH_NUM_TYPES; ++index)
			if (getDeathTypeFlag(formation->m_bannerCarrierHordeDeathType, static_cast<DeathType>(index)))
			{
				damage.in.m_deathType = static_cast<DeathType>(index);
				break;
			}
		const ContainedItemsList survivors = getContainList();
		for (Object* member : survivors)
			if (!member->isEffectivelyDead())
				member->attemptDamage(&damage);
		return;
	}
	const auto* type = TheThingFactory->findTemplate(m_replenishmentBanner, FALSE);
	const auto* data = findBannerData(type);
	if (!data)
		return;
	if (!allowsBannerSpawn(getObject()))
		return;

	const auto frame = TheGameLogic->getFrame();
	if (std::any_of(getContainList().begin(), getContainList().end(), isAttackingMelee))
		m_lastMeleeFrame = frame;
	const auto* banner = getBannerCarrier();
	if (!banner)
	{
		if (m_bannerRespawnFrame && frame >= m_bannerRespawnFrame &&
			(!m_lastMeleeFrame || frame - m_lastMeleeFrame >= data->m_meleeFreeBannerRespawnTime))
			addBannerCarrier(TRUE);
		return;
	}

	const auto& layout = getActiveFormation()->m_layout;
	Int payloadCount = 0;
	for (const auto& payload : layout.payloads())
		payloadCount += payload.count;
	if (!data->m_idleSpawnRate || !bannerUpgradeComplete(banner, *data) ||
		static_cast<Int>(getContainCount()) - 1 >= std::min(getContainMax(), payloadCount))
	{
		m_unitSpawnFrame = 0;
		return;
	}
	if (!m_unitSpawnFrame)
		m_unitSpawnFrame = frame + data->m_idleSpawnRate;
	if (frame >= m_unitSpawnFrame &&
		(!m_lastMeleeFrame || frame - m_lastMeleeFrame >= data->m_meleeFreeUnitSpawnTime))
	{
		replenishMember(*data);
		m_unitSpawnFrame = frame + data->m_idleSpawnRate;
	}
}

Object* HordeContain::replenishMember(const BannerCarrierUpdateModuleData& banner)
{
	Object* horde = getObject();
	if (!m_payloadCreated || m_initialPayloadPending || horde->isEffectivelyDead())
		return nullptr;
	const Int soldiers = std::count_if(getContainList().begin(), getContainList().end(), [this](const Object* member)
	{
		return !member->isEffectivelyDead() && !isBannerCarrier(member);
	});
	if (soldiers == 0 || soldiers >= getContainMax())
		return nullptr;

	const auto& layout = getActiveFormation()->m_layout;
	std::vector<bool> occupied(m_slotMembers.size(), false);
	for (std::size_t index = 0; index < m_slotMembers.size(); ++index)
		occupied[index] = m_slotMembers[index] != INVALID_ID;
	std::vector<std::string> presentTypes;
	if (layout.overfilled(getContainMax()))
	{
		presentTypes.reserve(static_cast<std::size_t>(soldiers));
		for (const Object* member : getContainList())
		{
			if (!member->isEffectivelyDead() && !isBannerCarrier(member))
				presentTypes.push_back(seatTypeOf(layout, member));
		}
	}
	const ThingTemplate* type = nullptr;
	const auto resolveType = [&type](const std::string& name) {
		type = TheThingFactory->findTemplate(name.c_str(), FALSE);
		return type != nullptr;
	};
	const HordeMemberSlot entry = layout.nextReplacement(getContainMax(), occupied, presentTypes, resolveType);
	if (!type || entry.slot < 0 || static_cast<size_t>(entry.slot) >= m_slotMembers.size())
		return nullptr;
	Object* member = TheThingFactory->newObject(type, horde->getTeam());
	OpenContain::addToContain(member, FALSE);
	GrantUpgradeCreate::completeInstantBuild(*member);
	if (member->getContainedBy() != horde)
	{
		TheGameLogic->destroyObject(member);
		return nullptr;
	}
	const auto id = member->getID();
	const Int assignedSlot = getMemberSlot(id);
	if (assignedSlot != entry.slot)
	{
		if (assignedSlot >= 0)
		{
			m_slotMembers[assignedSlot] = INVALID_ID;
			if (horde->isKindOf(KINDOF_CAVALRY))
				m_slotOffsets[entry.slot] = m_slotOffsets[assignedSlot];
		}
		m_slotMembers[entry.slot] = id;
		m_memberSlots.insert_or_assign(id, entry.slot);
	}
	const auto position = getMemberPosition(id, FALSE);
	member->setPosition(&position);
	member->setOrientation(horde->getOrientation());
	if (TheFXListStore && banner.m_unitSpawnFX.isNotEmpty())
		TheGameLogic->playFXObj(TheFXListStore->findFXList(banner.m_unitSpawnFX.str()), member);
	return member;
}

Bool HordeContain::skipsVictimInFlight(const Object* attacker, const Object* victim, AbleToAttackType attackType,
	KnockbackRules::TargetSearch pass, bool aiNewTarget)
{
	const PhysicsBehavior* physics = victim ? victim->getPhysics() : nullptr;
	if (!physics)
		return FALSE;
	const AIUpdateInterface* ai = attacker->getAI();
	return KnockbackRules::skipsNewVictimInFlight(pass, aiNewTarget,
		attackType == ATTACK_NEW_TARGET || attackType == ATTACK_NEW_TARGET_FORCED,
		physics->isInImpactFlight() != FALSE, ai && ai->getGoalObject() == victim,
		pass == KnockbackRules::TargetSearch::HordeFallback && isHordeMember(attacker));
}

Object* HordeContain::findAttackTarget(const Object* attacker, AbleToAttackType attackType,
	CommandSourceType source, [[maybe_unused]] WeaponSlotType slot, CanAttackResult* attackResult,
	KnockbackRules::TargetSearch search, HordeTarget::Choice choice) const
{
	if (attackResult)
		*attackResult = ATTACKRESULT_NOT_POSSIBLE;
	const Weapon* weapon = choice == HordeTarget::Choice::Draw ? attacker->getCurrentWeapon() : nullptr;
	if (!weapon || weapon->getTemplate()->isMeleeWeapon() || !isHordeMember(attacker) ||
		search != KnockbackRules::TargetSearch::Order)
		choice = HordeTarget::Choice::Nearest;
	bool hasUnskippedCandidate = false;
	bool skippedFlyer = false;
	const bool aiNewTarget = source == CMD_FROM_AI && attackType == ATTACK_NEW_TARGET;
	const auto pick = [&](KnockbackRules::TargetSearch pass, HordeTarget::Choice mode)
	{
		const auto eligible = [&](Object* candidate)
		{
			if (candidate->isEffectivelyDead() || get(candidate))
				return false;
			if (skipsVictimInFlight(attacker, candidate, attackType, pass, aiNewTarget))
			{
				skippedFlyer = true;
				return false;
			}
			hasUnskippedCandidate = true;
			return true;
		};
		const auto accept = [&](Object* candidate)
		{
			const auto result = attacker->getAbleToAttackSpecificObject(attackType, candidate, source, slot,
				pass == KnockbackRules::TargetSearch::HordeFallback ? pass : search);
			if (result != ATTACKRESULT_POSSIBLE && result != ATTACKRESULT_POSSIBLE_AFTER_MOVING)
				return false;
			if (attackResult)
				*attackResult = result;
			return true;
		};
		return HordeTarget::select(*getContainedItemsList(), *attacker->getPosition(), mode, eligible, accept,
			[] { return GameLogicRandomValueReal(0.0f, 1.0f); });
	};
	Object* victim = pick(KnockbackRules::TargetSearch::HordeFirstPass, choice);
	if (skippedFlyer && KnockbackRules::retryFlyingTargets(search, isHordeMember(attacker), hasUnskippedCandidate, skippedFlyer))
		return pick(KnockbackRules::TargetSearch::HordeFallback, HordeTarget::Choice::Nearest);
	return victim;
}

Object* HordeContain::findNearestLivingMember(const Coord3D& fromPos) const
{
	Object* nearest = nullptr;
	Real nearestDistance = 0.0f;
	for (Object* candidate : *getContainedItemsList())
	{
		if (candidate->isEffectivelyDead() || get(candidate))
			continue;
		const Coord3D& targetPos = *candidate->getPosition();
		const Real x = fromPos.x - targetPos.x;
		const Real y = fromPos.y - targetPos.y;
		const Real distance = x * x + y * y;
		if (nearest && (distance > nearestDistance ||
			(distance == nearestDistance && candidate->getID() >= nearest->getID())))
			continue;
		nearest = candidate;
		nearestDistance = distance;
	}
	return nearest;
}

Drawable* HordeContain::resolveSelection(Drawable* draw)
{
	const Object* member = draw ? draw->getObject() : nullptr;
	const Object* horde = member ? member->getContainedBy() : nullptr;
	if (get(horde) && !member->isEffectivelyDead() && horde->getDrawable())
		return horde->getDrawable();
	return draw;
}

Bool HordeContain::rankCanAttack(const Object* member) const
{
	if (isBannerCarrier(member))
	{
		const Weapon* rangefinder = getObject()->getCurrentWeapon();
		return HordeLayout::bannerCarrierCanAttack(rangefinder && !rangefinder->getTemplate()->isMeleeWeapon());
	}
	const Int slot = getMemberSlot(member->getID());
	const auto* data = getActiveFormation();
	const Int rank = slot >= 0 ? data->m_layout.slots()[slot].rank : 0;
	return HordeLayout::rankCanAttack(rank, data->m_ranksToReleaseWhenAttacking, data->m_ranksToJustFreeWhenAttacking);
}

Bool HordeContain::rankStopsAdvance(const Object* member) const
{
	const Int slot = getMemberSlot(member->getID());
	const auto* data = getActiveFormation();
	if (slot < 0)
		return FALSE;
	const Int rank = data->m_layout.slots()[slot].rank;
	const auto& ranks = data->m_ranksThatStopAdvance;
	return std::find(ranks.begin(), ranks.end(), rank) != ranks.end();
}

Real HordeContain::directionalVisionScale(const Object* target) const
{
	const Object* anchor = getObject();
	const auto& origin = *anchor->getPosition();
	const Real dx = target->getPosition()->x - origin.x;
	const Real dy = target->getPosition()->y - origin.y;
	const auto& direction = *anchor->getUnitDirectionVector2D();
	const Real forward = dx * direction.x + dy * direction.y;
	const Real halfDistanceSquared = (dx * dx + dy * dy) * 0.5f;
	const Bool axial = forward * forward >= halfDistanceSquared;
	if (axial && forward >= 0.0f)
		return 1.0f;
	const auto* data = getActiveFormation();
	const auto& object = anchor->getTemplate()->getRotWKObjectData();
	const Real override = axial ? data->m_visionRearOverride : data->m_visionSideOverride;
	return std::max(0.0f, override > 0.0f ? override : (axial ? object.visionRear : object.visionSide));
}

Bool HordeContain::isBehind(const Object* target) const
{
	const Object* anchor = getObject();
	const Coord2D to{target->getPosition()->x - anchor->getPosition()->x, target->getPosition()->y - anchor->getPosition()->y};
	const auto& direction = *anchor->getUnitDirectionVector2D();
	const Real forward = to.x * direction.x + to.y * direction.y;
	return forward < 0.0f && forward * forward >= (to.x * to.x + to.y * to.y) * 0.5f;
}

Real HordeContain::maximumVisionScale() const
{
	const auto* data = getActiveFormation();
	const auto& object = getObject()->getTemplate()->getRotWKObjectData();
	return std::max({1.0f,
		data->m_visionRearOverride > 0.0f ? data->m_visionRearOverride : object.visionRear,
		data->m_visionSideOverride > 0.0f ? data->m_visionSideOverride : object.visionSide});
}

const HordeBannerCarrierPosition* HordeContain::getBannerFormationPosition() const
{
	const auto* formation = getActiveFormation();
	const auto& positions = formation->m_bannerCarrierPositions.empty() ?
		getHordeContainModuleData()->m_bannerCarrierPositions : formation->m_bannerCarrierPositions;
	for (const auto& payload : formation->m_layout.payloads())
		for (const auto& banner : positions)
			if (stricmp(banner.unitType.c_str(), payload.name.c_str()) == 0)
				return &banner;
	return positions.empty() ? nullptr : &positions.front();
}

HordePoint HordeContain::getBannerOffset() const
{
	const auto* position = getBannerFormationPosition();
	return position ? position->position : HordePoint{};
}

HordePoint HordeContain::getFormationCenter() const
{
	HordePoint sum{};
	Real count = 0.0f;
	for (const auto& slot : getActiveFormation()->m_layout.slots())
	{
		sum.x += slot.position.x;
		sum.y += slot.position.y;
		count += 1.0f;
	}
	if (const auto* banner = getBannerFormationPosition())
	{
		sum.x += banner->position.x;
		sum.y += banner->position.y;
		count += 1.0f;
	}
	return count > 0.0f ? HordePoint{sum.x / count, sum.y / count} : HordePoint{};
}

AsciiString HordeContain::getBannerUnitType() const
{
	if (const auto* position = getBannerFormationPosition())
		return position->unitType.c_str();
	const auto& payloads = getActiveFormation()->m_layout.payloads();
	return payloads.empty() ? AsciiString() : AsciiString(payloads.front().name.c_str());
}

Coord3D HordeContain::getMemberPosition(ObjectID id, Bool followLeader) const
{
	const Object* horde = getObject();
	return getMemberPositionAt(id, followLeader, *horde->getPosition(), horde->getOrientation());
}

Real HordeContain::getLargestSeatDistance() const
{
	const auto& slots = getActiveFormation()->m_layout.slots();
	const HordePoint center = getFormationCenter();
	Real largest = 0.0f;
	for (std::size_t slot = 0; slot < slots.size(); ++slot)
	{
		const Real x = slots[slot].position.x + m_slotOffsets[slot].x - center.x;
		const Real y = slots[slot].position.y + m_slotOffsets[slot].y - center.y;
		largest = std::max(largest, std::fabs(x) + std::fabs(y));
	}
	return largest;
}

Coord3D HordeContain::getMemberPositionAt(ObjectID id, Bool followLeader, const Coord3D& anchorPos, Real anchorOrientation) const
{
	const Object* horde = getObject();
	Coord3D position = anchorPos;
	const auto& layout = getActiveFormation()->m_layout;
	const Int slot = getMemberSlot(id);
	if (slot >= 0)
	{
		const HordePoint center = getFormationCenter();
		HordePoint offset = layout.slots()[slot].position;
		offset.x += m_slotOffsets[slot].x - center.x;
		offset.y += m_slotOffsets[slot].y - center.y;
		const Int leaderSlot = followLeader ? layout.leaderSlot(slot) : -1;
		if (leaderSlot >= 0)
		{
			const Object* leader = TheGameLogic->findObjectByID(m_slotMembers[leaderSlot]);
			if (leader && !leader->isEffectivelyDead())
			{
				position = *leader->getPosition();
				offset.x -= layout.slots()[leaderSlot].position.x + m_slotOffsets[leaderSlot].x - center.x;
				offset.y -= layout.slots()[leaderSlot].position.y + m_slotOffsets[leaderSlot].y - center.y;
			}
		}
		const HordePoint axes = HordeLayout::formationAxes(anchorOrientation, Cos(anchorOrientation), Sin(anchorOrientation),
			!marchesOnFoot());
		const HordePoint worldOffset = HordeLayout::rotate(offset, axes.x, axes.y);
		position.x += worldOffset.x;
		position.y += worldOffset.y;
	}
	else
	{
		const Object* member = TheGameLogic->findObjectByID(id);
		if (member && member->getContainedBy() == horde && isBannerCarrier(member))
		{
			const HordePoint center = getFormationCenter();
			const HordePoint banner = getBannerOffset();
			const HordePoint offset = HordeLayout::rotate(HordePoint{banner.x - center.x, banner.y - center.y},
				Cos(anchorOrientation), Sin(anchorOrientation));
			position.x += offset.x;
			position.y += offset.y;
		}
	}
	const PathfindLayerEnum layer = horde->getLayer();
	if (layer == LAYER_WALL && TheAI && TheAI->pathfinder() && !TheAI->pathfinder()->isPointOnWall(&position))
		position = anchorPos;
	if (TheTerrainLogic)
		position.z = TheTerrainLogic->getLayerHeight(position.x, position.y, layer);
	return position;
}

namespace
{
#define FORMATION_LEAD_FRAMES ((8.0f / 30.0f) * LOGICFRAMES_PER_SECONDS_REAL)
#define FORMATION_CATCH_UP_PER_FRAME (1.0f - LogicRate::pow6(0.9f))

void avoidBlockingRanks(const HordeContain& horde, const Object& anchor, const Object& banner, HordeContain::FormationGoal& goal)
{
	const Coord3D& origin = *banner.getPosition();
	const Coord3D step = goal.slot - origin;
	const Real lengthSquared = sqr(step.x) + sqr(step.y);
	if (lengthSquared == 0.0f)
		return;

	const Coord3D& forward = *anchor.getUnitDirectionVector2D();
	const Real radius = banner.getGeometryInfo().getBoundingCircleRadius();
	Real front = -FAST_AS_POSSIBLE;
	Real left = 0.0f;
	Real right = 0.0f;
	Bool blocked = FALSE;
	for (const Object* rider : *horde.getContainedItemsList())
	{
		if (rider->isEffectivelyDead() || horde.getMemberSlot(rider->getID()) < 0)
			continue;
		const Coord3D delta = *rider->getPosition() - origin;
		const Real clearance = radius + rider->getGeometryInfo().getBoundingCircleRadius();
		const Real distance = delta.x * forward.x + delta.y * forward.y;
		const Real lateral = delta.y * forward.x - delta.x * forward.y;
		front = std::max(front, distance + clearance);
		left = std::min(left, lateral - clearance);
		right = std::max(right, lateral + clearance);
		const Real fraction = std::clamp((delta.x * step.x + delta.y * step.y) / lengthSquared, 0.0f, 1.0f);
		blocked |= sqr(delta.x - fraction * step.x) + sqr(delta.y - fraction * step.y) < sqr(clearance);
	}
	if (!blocked)
		return;

	const Real side = -left < right ? left : right;
	const Real ahead = left < 0.0f && right > 0.0f ? 0.0f : std::max(front, step.x * forward.x + step.y * forward.y);
	goal.position.x = origin.x + ahead * forward.x - side * forward.y;
	goal.position.y = origin.y + ahead * forward.y + side * forward.x;
	if (TheTerrainLogic)
		goal.position.z = TheTerrainLogic->getLayerHeight(goal.position.x, goal.position.y, anchor.getLayer());
	goal.distance = WWMath::SqrtfOrigin(sqr(ahead) + sqr(side));
}
}

HordeLayout::RiderRanks HordeContain::riderRanks() const
{
	HordeLayout::RiderRanks ranks;
	for (const Object* member : getContainList())
	{
		const auto* ai = member->getAI();
		const auto* loco = ai ? ai->getCurLocomotor() : nullptr;
		ranks.include(!member->isEffectivelyDead() && !isBannerCarrier(member) && getMemberSlot(member->getID()) >= 0,
			loco && loco->getAppearance() == LOCO_WHEELS_FOUR);
	}
	return ranks;
}

Bool HordeContain::usesCavalryStart() const
{
	const Bool cavalry = getObject()->isKindOf(KINDOF_CAVALRY);
	return cavalry && riderRanks().usesCavalryStart(cavalry);
}

static Bool hasHordeLocomotor(const Object& horde)
{
	const AIUpdateInterface* ai = horde.getAI();
	const Locomotor* locomotor = ai ? ai->getCurLocomotor() : nullptr;
	return locomotor && locomotor->getAppearance() == LOCO_HORDE;
}

Bool HordeContain::marchesOnFoot() const
{
	const Object* horde = getObject();
	return !horde->isKindOf(KINDOF_CAVALRY) || riderRanks().marchesOnFoot(TRUE, hasHordeLocomotor(*horde));
}

Bool HordeContain::hasMixedRanks() const
{
	const ThingTemplate* rank = nullptr;
	for (const Object* member : getContainList())
	{
		if (member->isEffectivelyDead() || isBannerCarrier(member) || getMemberSlot(member->getID()) < 0)
			continue;
		if (rank && !member->getTemplate()->isEquivalentTo(rank))
			return TRUE;
		rank = member->getTemplate();
	}
	return FALSE;
}

void HordeContain::startQuarrel(ObjectID& center, ObjectID& partner)
{
	std::vector<Object*> members;
	std::vector<QuarrelRules::Spot> spots;
	for (Object* member : *getContainedItemsList())
	{
		if (member->isEffectivelyDead() || !member->getAI() || isPendingMember(member->getID()))
			continue;
		members.push_back(member);
		spots.push_back({static_cast<unsigned>(member->getID()), member->getPosition()->x, member->getPosition()->y});
	}
	const QuarrelRules::Ring ring = QuarrelRules::ring(spots,
		[](int low, int high) { return GameLogicRandomValue(low, high); },
		[](float value) { return WWMath::SqrtfOrigin(value); });
	if (ring.center >= 0)
	{
		center = members[ring.center]->getID();
		partner = members[ring.partner]->getID();
	}
	for (const QuarrelRules::Place& place : ring.places)
	{
		Object* member = members[place.member];
		const Coord3D position = {place.x, place.y, member->getPosition()->z};
		member->getAI()->aiMoveToPosition(&position, CMD_FROM_SCRIPT);
	}
}

Bool HordeContain::getFormationGoal(const Object* member, FormationGoal& goal) const
{
	const Object* horde = getObject();
	if (horde->isEffectivelyDead() || (getMemberSlot(member->getID()) < 0 && !isBannerCarrier(member)) ||
		EmotionTrackerUpdate::isQuarrelling(horde))
		return FALSE;
	if (HordeWorkerAIUpdate::find(horde))
	{
		const auto* ai = member->getAIUpdateInterface();
		const auto* worker = ai ? ai->getDozerAIInterface() : nullptr;
		if (worker && worker->getCurrentTask() == DOZER_TASK_REPAIR)
			return FALSE;
	}

	const Coord3D& position = *member->getPosition();
	goal.turnInPlace = FALSE;
	goal.directStep = FALSE;
	goal.directRider = FALSE;
	goal.openingPause = FALSE;
	goal.reformingPlaces = FALSE;
	if (const auto move = m_backingMoves.find(member->getID());
		move != m_backingMoves.end() && TheGameLogic->getFrame() >= move->second.start)
	{
		goal.backing = TRUE;
		goal.backingSource = m_backingSource;
		goal.position = goal.slot = move->second.goal;
		const Real dx = goal.position.x - position.x;
		const Real dy = goal.position.y - position.y;
		goal.error = WWMath::SqrtfOrigin(dx * dx + dy * dy);
		goal.distance = goal.error;
		goal.facing = member->getOrientation();
		goal.speed = FAST_AS_POSSIBLE;
		goal.hordeMoving = FALSE;
		return TRUE;
	}

	goal.backing = FALSE;
	goal.backingSource = INVALID_ID;
	const AIUpdateInterface* hordeAI = horde->getAI();
	if (hordeAI && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
		(static_cast<const HordeAIUpdate*>(hordeAI)->isOpeningAmoebaAttack() ||
		 (static_cast<const HordeAIUpdate*>(hordeAI)->isFollowingMeleeMembers() &&
		  !isAmoebaMemberIdle(member->getID()))))
		return FALSE;
	goal.slot = getMemberPosition(member->getID(), FALSE);
	const Real dx = goal.slot.x - position.x;
	const Real dy = goal.slot.y - position.y;
	goal.error = sqrtf(dx * dx + dy * dy);
	goal.facing = horde->getOrientation();
	goal.position = goal.slot;

	const PhysicsBehavior* physics = horde->getPhysics();
	goal.hordeMoving = hordeAI && hordeAI->isMoving() && physics;
	goal.anchorStoppedAtDestination = goal.hordeMoving && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
		const_cast<HordeAIUpdate*>(static_cast<const HordeAIUpdate*>(hordeAI))->hasStoppedAtPlainDestination();
	const Bool hordeStopped = !goal.hordeMoving || goal.anchorStoppedAtDestination;
	const AIUpdateInterface* memberAI = member->getAI();
	const Bool routed = memberAI && memberAI->hasMemberRoute();
	const auto ranks = horde->isKindOf(KINDOF_CAVALRY) ? riderRanks() : HordeLayout::RiderRanks{};
	const Bool onFoot = ranks.marchesOnFoot(horde->isKindOf(KINDOF_CAVALRY), hasHordeLocomotor(*horde));
	const HordeAIUpdate* cavalryAI = !routed && ranks.usesCavalryStart(horde->isKindOf(KINDOF_CAVALRY)) &&
		hordeAI && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate")
		? static_cast<const HordeAIUpdate*>(hordeAI) : nullptr;
	if (cavalryAI && !hordeStopped)
	{
		if (memberAI && memberAI->isIdle())
		{
			const auto action = HordeLayout::riderWake(TheGameLogic->getFrame(), cavalryAI->getCavalryWakeFrame());
			if (action == HordeLayout::RiderWake::Sleep)
				return FALSE;
			goal.wakeOnly = action == HordeLayout::RiderWake::Wake;
		}
	}
	if (cavalryAI && m_hasPrevAnchorPose && memberAI && memberAI->getCurLocomotor() &&
		ranks.directTravel(cavalryAI->allowsDirectRiders(), horde->isKindOf(KINDOF_COMBO_HORDE), isBannerCarrier(member), routed))
	{
		if (!hordeStopped)
		{
			goal.slot = getMemberPositionAt(member->getID(), FALSE, m_prevAnchorPos, m_prevAnchorOrientation);
			goal.facing = m_prevAnchorOrientation;
		}
		const Real x = goal.slot.x - position.x;
		const Real y = goal.slot.y - position.y;
		goal.error = WWMath::SqrtfOrigin(x * x + y * y);
		const Real forward = x * Cos(goal.facing) + y * Sin(goal.facing);
		const Real cap = memberAI->getCurLocomotor()->getMaxSpeedForCondition(member->getBodyModule()->getDamageState(), member);
		goal.speed = HordeLayout::riderStep(goal.error, forward, stdAngleDiff(goal.facing, member->getOrientation()),
			cavalryAI->riderStarted(member->getID()), hordeStopped, cap);
		goal.turnInPlace = goal.speed == 0.0f;
		goal.position = goal.turnInPlace ? position : goal.slot;
		goal.distance = goal.error;
		goal.directStep = TRUE;
		goal.directRider = TRUE;
		return TRUE;
	}
	if (cavalryAI && !hordeStopped && cavalryAI->isWalkingToNewPlaces() && memberAI && memberAI->getCurLocomotor())
	{
		const BodyDamageType condition = member->getBodyModule()->getDamageState();
		const Real turnRate = memberAI->getCurLocomotor()->getMaxTurnRate(condition);
		const Real topStep = memberAI->getCurLocomotor()->getMaxSpeedForCondition(condition, member);
		goal.reformingPlaces = TRUE;
		goal.turnInPlace = !HordeLayout::walksToNewPlace(stdAngleDiff(goal.facing, member->getOrientation()), turnRate, goal.error, topStep);
		goal.directStep = !goal.turnInPlace;
		goal.position = goal.turnInPlace ? position : goal.slot;
		goal.speed = goal.turnInPlace ? 0.0f : FAST_AS_POSSIBLE;
		goal.distance = goal.turnInPlace ? 0.0f : goal.error;
		return TRUE;
	}
	if (cavalryAI && !hordeStopped)
	{
		const Locomotor* hordeLoco = hordeAI->getCurLocomotor();
		const Real hordeMaxSpeed = hordeLoco
			? hordeLoco->getMaxSpeedForCondition(horde->getBodyModule()->getDamageState(), horde) : 0.0f;
		const Bool lowSpeed = hordeLoco && hordeLoco->getRetailScalarSpeed() <= 0.25f * hordeMaxSpeed;
		if (HordeLayout::shouldHoldCavalryTurn(cavalryAI->isCavalryReforming(), lowSpeed, isHeadingAligned(goal.facing)))
		{
			goal.turnInPlace = TRUE;
			goal.position = position;
			goal.speed = 0.0f;
			goal.distance = 0.0f;
			return TRUE;
		}
	}
	if (hordeStopped)
	{
		goal.speed = FAST_AS_POSSIBLE;
		goal.distance = goal.error;
		if (hordeAI && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate"))
		{
			const auto* ai = static_cast<const HordeAIUpdate*>(hordeAI);
			const Bool paused = isAmoebaOpeningPause(member);
			goal.openingPause = HordeLayout::openingPauseArrival(paused, routed);
			if (paused)
				turnGoalToMeleeTarget(member, goal);
			goal.directStep = HordeLayout::directFootArrival(!onFoot, isBannerCarrier(member),
				ai->isMovingToPlainDestination(), ai->isEngaging() || ai->isCharging() || ai->hasRecentContact(), routed) ||
				goal.openingPause;
		}
		if (horde->isKindOf(KINDOF_CAVALRY) && isBannerCarrier(member))
			avoidBlockingRanks(*this, *horde, *member, goal);
		return TRUE;
	}

	if (onFoot && !isBannerCarrier(member))
	{
		const auto stepMode = HordeLayout::footFormationStep(FALSE, m_hasPrevAnchorPose, m_prevAnchorMoving);
		if (stepMode == HordeLayout::FootFormationStep::HoldStart)
		{
			goal.slot = position;
			goal.position = position;
			goal.error = 0.0f;
			goal.distance = 0.0f;
			goal.speed = 0.0f;
			goal.facing = m_prevAnchorOrientation;
			goal.directStep = TRUE;
			return TRUE;
		}
		if (stepMode == HordeLayout::FootFormationStep::PreviousSlot)
		{
			goal.slot = getMemberPositionAt(member->getID(), FALSE, m_prevAnchorPos, m_prevAnchorOrientation);
			const Real prevDx = goal.slot.x - position.x;
			const Real prevDy = goal.slot.y - position.y;
			goal.error = WWMath::SqrtfOrigin(prevDx * prevDx + prevDy * prevDy);
			goal.facing = m_prevAnchorOrientation;
		}
		goal.position = goal.slot;
		goal.distance = goal.error;
		goal.speed = FAST_AS_POSSIBLE;
		goal.directStep = TRUE;
		return TRUE;
	}

	const Coord3D& velocity = *physics->getVelocity();
	const Real hordeSpeed = WWMath::SqrtfOrigin(velocity.x * velocity.x + velocity.y * velocity.y);
	const Coord3D& anchor = *horde->getPosition();
	const Coord3D& destination = *hordeAI->getGoalPosition();
	const Real gx = destination.x - anchor.x;
	const Real gy = destination.y - anchor.y;
	Real remaining = WWMath::SqrtfOrigin(gx * gx + gy * gy);
	Real leadX = velocity.x * FORMATION_LEAD_FRAMES;
	Real leadY = velocity.y * FORMATION_LEAD_FRAMES;
	const Path* path = hordeAI->getPath();
	if (const ClosestPointOnPathInfo* point = path ? path->getCachedPointOnPath() : nullptr)
	{
		const Real pathX = point->posOnPath.x - anchor.x;
		const Real pathY = point->posOnPath.y - anchor.y;
		const Real length = WWMath::SqrtfOrigin(pathX * pathX + pathY * pathY);
		const Real scale = length > 0.0f ? std::min(1.0f, hordeSpeed * FORMATION_LEAD_FRAMES / length) : 0.0f;
		leadX = pathX * scale;
		leadY = pathY * scale;
		remaining = std::max(0.0f, point->distAlongPath);
	}
	goal.position.x += leadX;
	goal.position.y += leadY;
	if (TheTerrainLogic)
		goal.position.z = TheTerrainLogic->getLayerHeight(goal.position.x, goal.position.y, horde->getLayer());
	const Real behind = hordeSpeed > 0.0f ? (dx * velocity.x + dy * velocity.y) / hordeSpeed : goal.error;
	goal.speed = HordeLayout::memberFollowSpeed(hordeSpeed, behind, FORMATION_CATCH_UP_PER_FRAME);
	goal.distance = std::max(0.0f, behind) + remaining;
	return TRUE;
}

Bool HordeContain::canSteerToFormationGoal(const Object* member, const FormationGoal& goal)
{
	if (goal.turnInPlace)
		return !isDetouringToSlot(member, goal.slot);
	const Locomotor* locomotor = member->getAI()->getCurLocomotor();
	if (!locomotor)
		return FALSE;
	const auto surfaces = locomotor->getLegalSurfaces();
	const auto layer = member->getLayer();
	const Coord3D& position = *member->getPosition();
	Pathfinder* pathfinder = TheAI->pathfinder();
	if (!goal.backing && member->isKindOf(KINDOF_CAVALRY) &&
		locomotor->getAppearance() == LOCO_WHEELS_FOUR &&
		pathfinder->validMovementTerrain(layer, locomotor, &position) &&
		!pathfinder->isMovementSegmentPassable(member, surfaces, layer, position, goal.position, TRUE))
		return FALSE;
	return isFormationLineOpen(member, goal.position);
}

Bool HordeContain::isDetouringToSlot(const Object* member, const Coord3D& slot)
{
	const AIUpdateInterface* ai = member->getAI();
	const Bool followingPath = ai->hasMemberRoute() || (ai->isMoving() && ai->getPath() && !ai->isBlockedAndStuck());
	return followingPath && !TheAI->pathfinder()->isGroundPathPassable(member->getCrusherLevel() > 0, *member->getPosition(),
		member->getLayer(), slot, 1);
}

Bool HordeContain::isFormationLineOpen(const Object* member, const Coord3D& target)
{
	const Locomotor* locomotor = member->getAI()->getCurLocomotor();
	if (!locomotor)
		return FALSE;
	Pathfinder* pathfinder = TheAI->pathfinder();
	return pathfinder->validMovementTerrain(member->getLayer(), locomotor, &target) &&
		pathfinder->isLinePassable(member, locomotor->getLegalSurfaces(), member->getLayer(), *member->getPosition(), target, FALSE, TRUE);
}

void HordeContain::constrainGroundMovement(const Object* member, Coord3D& movement)
{
	if ((movement.x == 0.0f && movement.y == 0.0f) ||
		!std::isfinite(movement.x) || !std::isfinite(movement.y) ||
		member->isEffectivelyDead() || member->isSignificantlyAboveTerrain())
		return;
	const Bool isHordeMember = get(member->getContainedBy()) != nullptr;
	if (!isHordeMember && !get(member))
		return;

	const AIUpdateInterface* ai = member->getAI();
	const Locomotor* locomotor = ai ? ai->getCurLocomotor() : nullptr;
	if (!locomotor || !ai->isDoingGroundMovement())
		return;

	const Coord3D& position = *member->getPosition();
	const auto layer = member->getLayer();
	Pathfinder* pathfinder = TheAI->pathfinder();
	const auto surfaces = locomotor->getLegalSurfaces();
	if (!pathfinder->validMovementTerrain(layer, locomotor, &position))
		return;
	pathfinder->setIgnoreObstacleID(HordeEntryRules::movementObstacle(
		ai->getCurrentStateID() == AI_ENTER, ai->getIgnoredObstacleID(), INVALID_ID));
	const Bool terrainOnly = !isHordeMember ||
		!pathfinder->isMovementSegmentPassable(member, surfaces, layer, position, position, FALSE);
	const auto passable = [&](Real dx, Real dy) {
		const Coord3D next = {position.x + dx, position.y + dy, position.z};
		return pathfinder->isMovementSegmentPassable(member, surfaces, layer, position, next, terrainOnly);
	};
	if (!passable(movement.x, movement.y))
	{
		if (movement.y != 0.0f && passable(0.0f, movement.y))
			movement.x = 0.0f;
		else if (movement.x != 0.0f && passable(movement.x, 0.0f))
			movement.y = 0.0f;
		else
			movement.x = movement.y = 0.0f;
	}
	pathfinder->setIgnoreObstacleID(INVALID_ID);
}

void HordeContain::reassignSlotsByPosition(Real turnMagnitude, const Coord3D* anchorPos)
{
	const Object* horde = getObject();
	const HordeLayout& layout = getActiveFormation()->m_layout;
	const Bool cavalry = !marchesOnFoot();
	const Real angle = horde->getOrientation();
	const Real turn = cavalry ? -angle : angle;
	const HordePoint axes = HordeLayout::formationAxes(turn, Cos(turn), Sin(turn), cavalry);
	std::vector<ObjectID> ids;
	std::vector<int> current;
	std::vector<HordePoint> positions;
	std::vector<std::string> types;
	const Bool regroupByUnit = layout.overfilled(getContainMax());
	std::vector<bool> reserved(m_slotMembers.size(), false);
	for (std::size_t slot = 0; slot < m_slotMembers.size(); ++slot)
		reserved[slot] = m_slotMembers[slot] != INVALID_ID;
	const HordePoint center = getFormationCenter();
	for (const Object* member : getContainList())
	{
		const Int slot = getMemberSlot(member->getID());
		if (!HordeLayout::countsInMelee(member->isEffectivelyDead(), isPendingMember(member->getID()), slot >= 0))
			continue;
		HordePoint position{member->getPosition()->x, member->getPosition()->y};
		if (cavalry)
		{
			position = HordeLayout::rotate(HordeLayout::reformOffset(*member->getPosition(), *horde->getPosition(), anchorPos),
				axes.x, axes.y);
			position.x += center.x - m_slotOffsets[slot].x;
			position.y += center.y - m_slotOffsets[slot].y;
		}
		ids.push_back(member->getID());
		current.push_back(slot);
		positions.push_back(position);
		if (regroupByUnit)
			types.push_back(seatTypeOf(layout, member));
		reserved[slot] = false;
	}

	std::vector<HordePoint> places;
	if (!cavalry)
	{
		std::vector<HordePoint> slotOffsets;
		slotOffsets.reserve(m_slotOffsets.size());
		for (const auto& offset : m_slotOffsets)
			slotOffsets.push_back({offset.x, offset.y});
		const Coord3D& anchor = anchorPos ? *anchorPos : *horde->getPosition();
		places = layout.placesAt({anchor.x, anchor.y}, axes, center, slotOffsets);
		std::vector<std::size_t> order(ids.size());
		for (std::size_t i = 0; i < order.size(); ++i)
			order[i] = i;
		std::sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
			return ids[a] < ids[b];
		});
		std::vector<ObjectID> sortedIds(ids.size());
		std::vector<int> sortedCurrent(current.size());
		std::vector<HordePoint> sortedPositions(positions.size());
		std::vector<std::string> sortedTypes(types.size());
		for (std::size_t i = 0; i < order.size(); ++i)
		{
			if (regroupByUnit)
				sortedTypes[i] = types[order[i]];
			sortedIds[i] = ids[order[i]];
			sortedCurrent[i] = current[order[i]];
			sortedPositions[i] = positions[order[i]];
		}
		ids.swap(sortedIds);
		current.swap(sortedCurrent);
		positions.swap(sortedPositions);
		types.swap(sortedTypes);
	}

	const std::vector<int> slots = cavalry
		? layout.nearestSlots(current, positions, WWMath::SqrtfOrigin, turnMagnitude, reserved)
		: layout.farthestFirstSlots(current, positions, reserved, places, types);
	std::vector<ObjectID> members(m_slotMembers.size(), INVALID_ID);
	std::vector<Coord2D> offsets(cavalry ? m_slotOffsets.size() : 0, Coord2D{0.0f, 0.0f});
	for (std::size_t index = 0; index < m_slotMembers.size(); ++index)
	{
		if (reserved[index])
		{
			members[index] = m_slotMembers[index];
			if (cavalry)
				offsets[index] = m_slotOffsets[index];
		}
	}
	for (std::size_t index = 0; index < ids.size(); ++index)
	{
		const Int slot = slots[index];
		if (slot < 0 || members[slot] != INVALID_ID)
			return;
		members[slot] = ids[index];
		if (cavalry)
			offsets[slot] = m_slotOffsets[current[index]];
	}
	m_slotMembers.swap(members);
	if (cavalry)
		m_slotOffsets.swap(offsets);
	rebuildMemberSlots();
	for (Object* member : getContainList())
		updateRankWeaponConditions(member);
}

void HordeContain::followMemberAtCenter()
{
	std::vector<const Object*> members;
	for (const Object* member : getContainList())
	{
		if (get(member) || !HordeLayout::countsInMelee(member->isEffectivelyDead(), isPendingMember(member->getID()),
			getMemberSlot(member->getID()) >= 0 || isBannerCarrier(member)))
			continue;
		members.push_back(member);
	}
	if (members.empty())
		return;
	std::sort(members.begin(), members.end(), [](const Object* left, const Object* right) {
		return left->getID() < right->getID();
	});
	std::vector<HordePoint> positions;
	positions.reserve(members.size());
	for (const Object* member : members)
		positions.push_back({member->getPosition()->x, member->getPosition()->y});
	getObject()->setPosition(members[HordeLayout::centreIndex(positions)]->getPosition());
}

static HordeMelee::Overlap meleeOverlap(const Object* member, const CellReach::Footprint& area, Int dx, Int dy)
{
	Pathfinder* pathfinder = TheAI->pathfinder();
	const Locomotor* locomotor = member->getAI()->getCurLocomotor();
	return HordeMelee::inspect(area, dx, dy, [&](Int x, Int y) {
		PathfindCell* cell = pathfinder->getCell(member->getLayer(), x, y);
		if (!cell || !locomotor || ((dx || dy) && !pathfinder->validMovementPosition(
			member->getCrusherLevel() > 0, locomotor->getLegalSurfaces(), cell)))
			return HordeMelee::Overlap{0, true};
		HordeMelee::Overlap claim;
		cell->forEachGoalUnit([&](ObjectID id) {
			if (id == member->getID())
				return;
			const Object* owner = TheGameLogic->findObjectByID(id);
			if (!owner || owner->isEffectivelyDead())
				return;
			claim.addOwner(HordeContain::get(owner) != nullptr,
				owner->isKindOf(KINDOF_IMMOBILE) || !owner->getAI() || owner->getAI()->isBlockedAndStuck());
		});
		return claim;
	});
}

void HordeContain::turnGoalToMeleeTarget(const Object* member, FormationGoal& goal) const
{
	const Object* target = TheGameLogic->findObjectByID(m_meleeTargetID);
	if (!target || target->isEffectivelyDead())
		return;
	if (target->getContainedBy())
		target = target->getContainedBy();
	const Coord3D& anchor = *getObject()->getPosition();
	const Real heading = WWMath::Atan2(target->getPosition()->y - anchor.y, target->getPosition()->x - anchor.x);
	goal.slot = goal.position = getMemberPositionAt(member->getID(), FALSE, anchor, heading);
	const Real x = goal.slot.x - member->getPosition()->x;
	const Real y = goal.slot.y - member->getPosition()->y;
	goal.error = goal.distance = WWMath::SqrtfOrigin(x * x + y * y);
}

void HordeContain::takeMeleeStep(Object* member, const Coord3D& next) const
{
	const Coord3D previous = *member->getPosition();
	if (!HordeMelee::movesMember(previous, next))
		return;
	member->setOrientation(WWMath::Atan2Origin(next.y - previous.y, next.x - previous.x));
	member->setPosition(&next);
	TheAI->pathfinder()->updatePos(member, &next);
	member->setModelConditionState(MODELCONDITION_MOVING);
	TheGameLogic->interpolateDrawablePosition(member->getID(), previous, next, 1);
}

void HordeContain::forgetUnreachedAmoebaCell(const Object* member)
{
	if (const auto it = m_amoebaHistory.find(member->getID()); it != m_amoebaHistory.end())
		HordeMelee::forgetUnreachedCell(it->second, TheAI->pathfinder()->getCellFootprint(member));
}

void HordeContain::updateAmoebaMelee(Object* target, const HordeContainModuleData::MeleeBehavior& melee,
	Bool usePause, Bool freshStart)
{
	Object* horde = getObject();
	if (!horde || !target)
		return;
	const Object* facingTarget = target->getContainedBy() ? target->getContainedBy() : target;
	const Coord3D* hordePos = horde->getPosition();
	const Coord3D* targetPos = facingTarget->getPosition();
	const Real desiredAngle = WWMath::Atan2(targetPos->y - hordePos->y, targetPos->x - hordePos->x);
	const Real turn = stdAngleDiff(desiredAngle, horde->getOrientation());
	if (target->getID() != m_meleeTargetID)
	{
		m_meleeTargetID = target->getID();
		m_amoebaHistory.clear();
		if (melee.idleModelConditions.any())
		{
			for (const auto& [id, slot] : m_amoebaIdle)
				if (slot.idle)
					if (Object* member = TheGameLogic->findObjectByID(id))
						member->clearModelConditionFlags(melee.idleModelConditions);
		}
		m_amoebaIdle.clear();
		if (usePause && !freshStart)
		{
			for (Object* member : getContainList())
				if (member && !member->isEffectivelyDead())
					m_amoebaIdle[member->getID()].reset(melee.delayUntilIdle);
		}
		horde->setOrientation(horde->getOrientation() + turn);
		if (fabs(turn) > 0.5235f)
			reassignSlotsByPosition();
	}
	else
	{
		horde->setOrientation(horde->getOrientation() + turn);
	}
}

void HordeContain::stopAmoebaMelee()
{
	if (m_meleeTargetID == INVALID_ID)
		return;
	m_meleeTargetID = INVALID_ID;
	m_amoebaHistory.clear();
	const auto& flags = getActiveFormation()->m_meleeBehavior.idleModelConditions;
	if (flags.any())
	{
		for (const auto& [id, slot] : m_amoebaIdle)
			if (slot.idle)
				if (Object* member = TheGameLogic->findObjectByID(id))
					member->clearModelConditionFlags(flags);
	}
	m_amoebaIdle.clear();
}

Bool HordeContain::isAmoebaMemberIdle(ObjectID id) const
{
	const auto it = m_amoebaIdle.find(id);
	return it != m_amoebaIdle.end() && it->second.idle;
}

Bool HordeContain::isAmoebaOpeningPause(const Object* member) const
{
	const auto it = m_amoebaIdle.find(member->getID());
	return it != m_amoebaIdle.end() && it->second.inOpeningPause();
}

void HordeContain::openAmoebaMelee()
{
	for (const Object* member : getContainList())
		if (member && !member->isEffectivelyDead() && !isPendingMember(member->getID()))
			m_amoebaIdle[member->getID()].openingCommand();
}

void HordeContain::leaveOutOfAmoebaPause(const Object* member)
{
	if (const auto it = m_amoebaIdle.find(member->getID()); it != m_amoebaIdle.end())
		it->second.hordeLeftOut(HordeMelee::updatesBeforeHorde(member->getID(), getObject()->getID()));
}

void HordeContain::resetAmoebaPause(Object* member, const HordeContainModuleData::MeleeBehavior& melee)
{
	if (!member)
		return;
	auto& slot = m_amoebaIdle[member->getID()];
	if (slot.idle && melee.idleModelConditions.any())
		member->clearModelConditionFlags(melee.idleModelConditions);
	slot.attack(melee.delayUntilIdle);
}

void HordeContain::restartAmoebaClock(Object* member, const HordeContainModuleData::MeleeBehavior& melee)
{
	const auto it = m_amoebaIdle.find(member->getID());
	if (it == m_amoebaIdle.end())
		return;
	if (it->second.idle && melee.idleModelConditions.any())
		member->clearModelConditionFlags(melee.idleModelConditions);
	it->second.reset(melee.delayUntilIdle);
}

Bool HordeContain::tickAmoebaPause(Object* member, const HordeContainModuleData::MeleeBehavior& melee)
{
	if (!member)
		return TRUE;
	auto& slot = m_amoebaIdle[member->getID()];
	const bool wasIdle = slot.idle;
	const UnsignedInt minDelay = melee.delayRandomActivateMin;
	const UnsignedInt maxDelay = std::max(minDelay, melee.delayRandomActivateMax);
	const bool active = slot.step(melee.delayUntilIdle, [&]() -> unsigned int {
		return static_cast<unsigned int>(
			GameLogicRandomValue(static_cast<Int>(minDelay), static_cast<Int>(maxDelay)));
	});
	if (slot.idle != wasIdle && melee.idleModelConditions.any())
	{
		if (slot.idle)
			member->setModelConditionFlags(melee.idleModelConditions);
		else
			member->clearModelConditionFlags(melee.idleModelConditions);
	}
	return active ? TRUE : FALSE;
}

Bool HordeContain::chooseAmoebaStep(Object* member, const Object* target,
	const HordeContainModuleData::MeleeBehavior& melee, Coord3D& outPos)
{
	const Object* horde = getObject();
	if (!horde || !member || !target)
		return FALSE;

	const Coord3D& anchorPos = *horde->getPosition();
	const Coord3D& memberPos = *member->getPosition();
	const auto area = TheAI->pathfinder()->getCellFootprint(member);
	const auto historyIt = m_amoebaHistory.find(member->getID());
	const UnsignedInt frame = TheGameLogic->getFrame();
	const HordeContain* enemyHorde = HordeContain::get(target);
	const auto* ai = horde->getAI();
	const Bool stepping = ai && ai->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
		(static_cast<const HordeAIUpdate*>(ai)->isOpeningAmoebaAttack() ||
		 static_cast<const HordeAIUpdate*>(ai)->isFollowingMeleeMembers());

	const Int current = stepping ? meleeOverlap(member, area, 0, 0).count : 0;
	HordeMelee::Choice choice(area);
	Bool sawOutsideOuter = FALSE;
	Coord3D bestPos = memberPos;
	Bool validCell[3][3] = {};

	for (Int ix = -1; ix <= 1; ++ix)
	{
		for (Int iy = -1; iy <= 1; ++iy)
		{
			if (ix == 0 && iy == 0)
				continue;
			if (historyIt != m_amoebaHistory.end() &&
				HordeMelee::visitedRecently(historyIt->second, area.x + ix, area.y + iy, frame))
				continue;

			Coord3D candPos{
				memberPos.x + static_cast<Real>(ix * 10),
				memberPos.y + static_cast<Real>(iy * 10),
				memberPos.z
			};
			if (TheTerrainLogic)
				candPos.z = TheTerrainLogic->getLayerHeight(candPos.x, candPos.y, member->getLayer());
			if (stepping && !meleeOverlap(member, area, ix, iy).allows(current))
				continue;
			validCell[ix + 1][iy + 1] = TRUE;

			const Real stepAngle = WWMath::Atan2(candPos.y - memberPos.y, candPos.x - memberPos.x);
			Real score = 10000.0f - fabs(stdAngleDiff(stepAngle, member->getOrientation())) * melee.facingBonus * 0.31836995f;

			const Object* refTarget = enemyHorde ? enemyHorde->findNearestLivingMember(candPos) : target;
			if (!refTarget)
				refTarget = target;

			const Coord3D& refPos = *refTarget->getPosition();
			const Bool atStructure = refTarget->isKindOf(KINDOF_STRUCTURE);
			if (HordeMelee::angleRejectsStep(memberPos, candPos, refPos,
				refTarget->getGeometryInfo().getBoundingCircleRadius(), atStructure, melee.angleLimitCos,
				WWMath::SqrtfOrigin))
				continue;

			const Real rdx = candPos.x - refPos.x;
			const Real rdy = candPos.y - refPos.y;
			score -= WWMath::SqrtfOrigin(rdx * rdx + rdy * rdy);

			const Real adx = anchorPos.x - candPos.x;
			const Real ady = anchorPos.y - candPos.y;
			const Real anchorDistSq = adx * adx + ady * ady;
			const Real outer = atStructure ? melee.outerRangeBuildings : melee.outerRange;
			if (outer > 0.0f && anchorDistSq > outer * outer)
			{
				sawOutsideOuter = TRUE;
				continue;
			}
			if (melee.innerRange > 0.0f && anchorDistSq > melee.innerRange * melee.innerRange)
				score -= WWMath::SqrtfOrigin(anchorDistSq);

			if (choice.consider(ix, iy, score))
				bestPos = candPos;
		}
	}

	if (choice.score < 1.0f && sawOutsideOuter)
	{
		for (Int ix = -1; ix <= 1; ++ix)
		{
			for (Int iy = -1; iy <= 1; ++iy)
			{
				if ((ix == 0 && iy == 0) || !validCell[ix + 1][iy + 1])
					continue;
				Coord3D candPos{
					memberPos.x + static_cast<Real>(ix * 10),
					memberPos.y + static_cast<Real>(iy * 10),
					memberPos.z
				};
				if (TheTerrainLogic)
					candPos.z = TheTerrainLogic->getLayerHeight(candPos.x, candPos.y, member->getLayer());
				const Real adx = anchorPos.x - candPos.x;
				const Real ady = anchorPos.y - candPos.y;
				const Real score = 1000000.0f - (adx * adx + ady * ady);
				if (choice.consider(ix, iy, score))
					bestPos = candPos;
			}
		}
	}

	if (choice.x != area.x || choice.y != area.y)
		HordeMelee::rememberCell(m_amoebaHistory[member->getID()], {choice.x, choice.y, frame});
	if (stepping)
		TheAI->pathfinder()->updateGoal(member, &choice.goal(memberPos, bestPos), member->getLayer());
	if (choice.score <= 0.0f)
		return FALSE;
	outPos = bestPos;
	return TRUE;
}

const HordeContainModuleData* HordeContain::findAlternateFormation() const
{
	const AsciiString& name = getHordeContainModuleData()->m_alternateFormation;
	const ThingTemplate* alternate = name.isEmpty() ? nullptr : TheThingFactory->findTemplate(name, FALSE);
	if (!alternate || alternate == getObject()->getTemplate())
		return nullptr;

	const ModuleInfo& modules = alternate->getBehaviorModuleInfo();
	for (Int i = modules.getCount() - 1; i >= 0; --i)
	{
		const AsciiString module = modules.getNthName(i);
		if (module.compareNoCase("HordeContain") == 0 || module.compareNoCase("HorseHordeContain") == 0 ||
			module.compareNoCase("AODHordeContain") == 0)
		{
			const auto* data = static_cast<const HordeContainModuleData*>(modules.getNthData(i));
			if (!data->m_layout.slots().empty())
				return data;
		}
	}
	return nullptr;
}

const HordeContainModuleData* HordeContain::getActiveFormation() const
{
	return m_formationOverride ? m_formationOverride : getHordeContainModuleData();
}

Bool HordeContain::isAlternateFormation() const
{
	return getHordeContainModuleData()->m_alternateFormation.isNotEmpty() &&
		!getActiveFormation()->m_thisFormationIsTheMainFormation;
}

Bool HordeContain::canSetAlternateFormation(Bool alternate) const
{
	const auto* other = m_formationOverride ? getHordeContainModuleData() : findAlternateFormation();
	if (!other || getContainCount() == 0)
		return FALSE;
	if (alternate == isAlternateFormation())
		return TRUE;
	const auto living = std::count_if(getContainList().begin(), getContainList().end(),
		[this](const Object* member) { return !member->isEffectivelyDead() && !isBannerCarrier(member); });
	return other->m_thisFormationIsTheMainFormation != alternate && living >= other->m_minimumHordeSize &&
		static_cast<std::size_t>(living) <= other->m_layout.slots().size();
}

void HordeContain::updateFormationModelConditions(Object* object) const
{
	if (isAlternateFormation())
	{
		if (BodyModuleInterface* body = object->getBodyModule())
			body->setArmorSetFlag(ARMORSET_ALTERNATE_FORMATION);
		object->clearModelConditionState(MODELCONDITION_PRIMARY_FORMATION);
		object->setModelConditionState(MODELCONDITION_ALTERNATE_FORMATION);
	}
	else
	{
		if (BodyModuleInterface* body = object->getBodyModule())
			body->clearArmorSetFlag(ARMORSET_ALTERNATE_FORMATION);
		object->clearModelConditionState(MODELCONDITION_ALTERNATE_FORMATION);
		object->setModelConditionState(MODELCONDITION_PRIMARY_FORMATION);
	}
}

void HordeContain::setAlternateFormation(Bool alternate)
{
	if (!QuarrelRules::beginFormationChange(isAlternateFormation(), alternate, canSetAlternateFormation(alternate),
		[this] { EmotionTrackerUpdate::endQuarrel(getObject()); }))
		return;

	RotwkModifierModules::removeHordeFormationModifiers( getObject() );
	m_formationOverride = m_formationOverride ? nullptr : findAlternateFormation();
	RotwkModifierModules::applyHordeFormationModifiers( getObject() );
	const HordeLayout& layout = getActiveFormation()->m_layout;
	std::vector<ObjectID> members(layout.slots().size(), INVALID_ID);
	std::vector<Coord2D> offsets(members.size(), Coord2D{0.0f, 0.0f});
	const Bool cavalry = getObject()->isKindOf(KINDOF_CAVALRY);
	if (!cavalry)
		HordeLayout::resetFootOffsets(offsets, getActiveFormation()->m_randomOffset,
			[](Real extent) { return GameLogicRandomValueReal(-extent, extent); });
	std::vector<bool> occupied(members.size(), false);
	updateFormationModelConditions(getObject());
	for (Object* member : getContainList())
	{
		if (member->isEffectivelyDead())
			continue;
		const Int slot = isBannerCarrier(member) ? -1 : layout.findSlot(seatTypeOf(layout, member), occupied);
		if (slot >= 0)
		{
			members[slot] = member->getID();
			occupied[slot] = true;
			const Int previous = getMemberSlot(member->getID());
			if (cavalry && previous >= 0)
				offsets[slot] = m_slotOffsets[previous];
		}
		updateFormationModelConditions(member);
		if (isBannerCarrier(member))
			if (auto* banner = BannerCarrierUpdate::find(member))
				banner->applyMorph(getBannerUnitType());
	}
	m_slotMembers.swap(members);
	m_slotOffsets.swap(offsets);
	rebuildMemberSlots();
	reassignSlotsByPosition();
	if (Object* anchor = getObject())
	{
		const Coord3D* pos = anchor->getPosition();
		if (pos->x || pos->y || pos->z)
			anchor->handlePartitionCellMaintenance();
	}
}

void HordeContain::updateRankWeaponConditions(Object* member) const
{
	if (isBannerCarrier(member) || member->isEffectivelyDead())
		return;
	const auto collect = [](const HordeContainModuleData* formation, WeaponSetFlags& flags)
	{
		for (const auto& info : formation->m_rankInfos)
		{
			if (info.grantedWeaponCondition >= 0)
				flags.set(static_cast<WeaponSetType>(info.grantedWeaponCondition));
			if (info.revokedWeaponCondition >= 0)
				flags.set(static_cast<WeaponSetType>(info.revokedWeaponCondition));
		}
	};
	WeaponSetFlags controlled;
	collect(getHordeContainModuleData(), controlled);
	if (const auto* alternate = findAlternateFormation())
		collect(alternate, controlled);
	if (!controlled.any())
		return;

	WeaponSetFlags absent = getObject()->getWeaponSetFlags();
	absent.flip();
	WeaponSetFlags desired = controlled;
	desired.clear(absent);
	const Int slot = getMemberSlot(member->getID());
	if (slot >= 0)
	{
		const auto* formation = getActiveFormation();
		const auto& rank = formation->m_rankInfos[formation->m_layout.slots()[slot].rankInfoIndex];
		if (rank.revokedWeaponCondition >= 0)
			desired.clear(static_cast<WeaponSetType>(rank.revokedWeaponCondition));
		if (rank.grantedWeaponCondition >= 0)
			desired.set(static_cast<WeaponSetType>(rank.grantedWeaponCondition));
	}
	controlled.clear(desired);
	member->setWeaponSetFlags(controlled, FALSE);
	member->setWeaponSetFlags(desired, TRUE);
}

void HordeContain::toggleWeaponSet(const WeaponSetFlags& flags, Bool enabled)
{
	getObject()->setWeaponSetFlags(flags, enabled);
	for (Object* member : getContainList())
		if (!member->isEffectivelyDead())
		{
			member->setWeaponSetFlags(flags, enabled);
			updateRankWeaponConditions(member);
		}
}

Bool HordeContain::splitHorde(std::vector<Object*>* results)
{
	Object* anchor = getObject();
	const auto* formation = getActiveFormation();
	const auto& definitions = formation->m_splitHordes.empty() ?
		getHordeContainModuleData()->m_splitHordes : formation->m_splitHordes;
	if (anchor->isEffectivelyDead() || !m_payloadCreated || definitions.empty() ||
		anchor->getContainedBy())
		return FALSE;

	struct SplitGroup
	{
		const ThingTemplate* type = nullptr;
		std::vector<Object*> members;
		Object* result = nullptr;
		HordeContain* contain = nullptr;
	};
	struct SplitCohort
	{
		const ThingTemplate* type;
		Int rank;
		std::vector<Object*> members;
	};
	const auto matchesUnit = [](const ThingTemplate* member, const ThingTemplate* unit) -> Bool
	{
		if (!unit)
			return FALSE;
		const auto hasAlias = [](const ThingTemplate* type, const AsciiString& name)
		{
			const auto& aliases = type->getRotWKObjectData().equivalentTo;
			return std::any_of(aliases.begin(), aliases.end(), [&](const AsciiString& alias) { return alias.compareNoCase(name) == 0; });
		};
		const auto& aliases = member->getRotWKObjectData().equivalentTo;
		return member->isEquivalentTo(unit) || hasAlias(member, unit->getName()) || hasAlias(unit, member->getName()) ||
			std::any_of(aliases.begin(), aliases.end(), [&](const AsciiString& alias) { return hasAlias(unit, alias); });
	};
	Object* banner = nullptr;
	std::vector<SplitCohort> cohorts;
	for (Object* member : getContainList())
	{
		if (member->isEffectivelyDead())
			continue;
		if (isBannerCarrier(member))
		{
			banner = member;
			continue;
		}
		const Int slot = getMemberSlot(member->getID());
		const Int rank = formation->m_rankSplit && slot >= 0 ? formation->m_layout.slots()[slot].rank : 0;
		const ThingTemplate* memberType = member->getTemplate();
		const auto cohort = std::find_if(cohorts.begin(), cohorts.end(), [&](const SplitCohort& candidate)
		{
			return candidate.rank == rank && matchesUnit(candidate.type, memberType);
		});
		if (cohort != cohorts.end())
			cohort->members.push_back(member);
		else
			cohorts.push_back({ memberType, rank, { member } });
	}
	std::vector<SplitGroup> groups(definitions.size());
	for (std::size_t index = 0; index < definitions.size(); ++index)
	{
		const auto& def = definitions[index];
		auto& group = groups[index];
		group.type = TheThingFactory->findTemplate(def.result.c_str(), FALSE);
		if (!group.type || !group.type->isKindOf(KINDOF_HORDE))
			return FALSE;
		const ThingTemplate* unitType = TheThingFactory->findTemplate(def.unitType.c_str(), FALSE);
		const Int rank = formation->m_rankSplit ? def.rankNumber : 0;
		const auto cohort = std::find_if(cohorts.begin(), cohorts.end(), [&](const SplitCohort& candidate)
		{
			return !candidate.members.empty() && candidate.rank == rank && matchesUnit(candidate.type, unitType);
		});
		if (cohort != cohorts.end())
			group.members.swap(cohort->members);
	}
	for (auto& group : groups)
	{
		group.result = TheThingFactory->newObject(group.type, anchor->getTeam());
		group.contain = const_cast<HordeContain*>(get(group.result));
		if (!group.contain || group.members.size() > static_cast<std::size_t>(group.contain->getContainMax()))
		{
			for (auto& created : groups)
				if (created.result)
					TheGameLogic->destroyObject(created.result);
			return FALSE;
		}
		group.contain->m_payloadCreated = TRUE;
	}

	const Real experience = anchor->getExperienceTracker()->getRetailExperience();
	const AsciiString recoveringBanner = m_replenishmentBanner;
	const UnsignedInt bannerRespawnFrame = m_bannerRespawnFrame;
	const UnsignedInt unitSpawnFrame = m_unitSpawnFrame;
	for (const auto& cohort : cohorts)
	{
		for (Object* member : cohort.members)
		{
			if (auto* ai = member->getAI())
				ai->aiIdle(CMD_FROM_SCRIPT);
			removeFromContain(member);
			auto* tracker = member->getExperienceTracker();
			if (tracker->getExperienceSink() == anchor->getID())
				tracker->setExperienceSink(INVALID_ID);
		}
	}
	for (auto& group : groups)
	{
		if (group.members.empty())
		{
			TheGameLogic->destroyObject(group.result);
			continue;
		}
		Coord3D center{};
		for (const Object* member : group.members)
		{
			center.x += member->getPosition()->x;
			center.y += member->getPosition()->y;
		}
		center.x /= group.members.size();
		center.y /= group.members.size();
		center.z = TheTerrainLogic->getGroundHeight(center.x, center.y);
		group.result->setPosition(&center);
		group.result->setOrientation(anchor->getOrientation());
		auto* tracker = group.result->getExperienceTracker();
		tracker->advanceRetailLevel(experience, FALSE);
		if (const auto* sourceStance = StancesBehavior::find(anchor))
			if (auto* stance = StancesBehavior::find(group.result))
				stance->setStance(sourceStance->getStance());
		RotwkModifierModules::applyHordeFormationModifiers(group.result);

		group.contain->enableLoadSounds(FALSE);
		for (Object* member : group.members)
		{
			if (auto* ai = member->getAI())
				ai->aiIdle(CMD_FROM_SCRIPT);
			removeFromContain(member);
			group.contain->OpenContain::addToContain(member, FALSE);
			if (member->getExperienceTracker()->getExperienceSink() == anchor->getID())
				member->getExperienceTracker()->setExperienceSink(group.result->getID());
		}
		if (results)
			results->push_back(group.result);
		const auto& allowed = group.contain->getHordeContainModuleData()->m_bannerCarriersAllowed;
		const auto acceptsBanner = [&](const AsciiString& name)
		{
			return std::any_of(allowed.begin(), allowed.end(), [&](const AsciiString& candidate)
				{ return candidate.compareNoCase(name) == 0; });
		};
		group.contain->m_lastMeleeFrame = m_lastMeleeFrame;
		if (banner && acceptsBanner(banner->getTemplate()->getName()))
		{
			removeFromContain(banner);
			group.contain->OpenContain::addToContain(banner, FALSE);
			group.contain->m_unitSpawnFrame = unitSpawnFrame;
			banner = nullptr;
		}
		else if (bannerRespawnFrame && acceptsBanner(recoveringBanner))
		{
			group.contain->m_replenishmentBanner = recoveringBanner;
			group.contain->m_bannerRespawnFrame = bannerRespawnFrame;
		}
		group.contain->onRankAdvanced(tracker->getRank());
		group.contain->enableLoadSounds(TRUE);
	}
	if (banner)
	{
		removeFromContain(banner);
		TheGameLogic->destroyObject(banner);
	}
	TheGameLogic->destroyObject(anchor);
	return TRUE;
}

DisabledMaskType HordeContain::getDisabledTypesToProcess() const
{
	return MAKE_DISABLED_MASK(DISABLED_HELD);
}

UpdateSleepTime HordeContain::update()
{
	const auto sleep = TransportContain::update();
	if (getObject()->isEffectivelyDead())
		return sleep;

	for (auto it = getContainList().begin(); it != getContainList().end(); )
	{
		Object* member = *it++;
		if (member->isEffectivelyDead())
			removeFromContain(member);
	}
	if (m_initialPayloadPending)
		return sleep;
	if (getContainCount() == 0 && (m_hadMembers ||
		(m_payloadCreated && TheGameLogic->getFrame() >= m_payloadFrame + 3 &&
			hasUnknownPayload(getHordeContainModuleData()->m_layout))))
	{
		Object* horde = getObject();
		horde->setModelConditionState(MODELCONDITION_HORDE_EMPTY);
		horde->setEffectivelyDead(TRUE);
		DamageInfo damage;
		horde->onDie(&damage);
		TheGameLogic->destroyObject(horde);
	}
	else
	{
		updateFlankState();
		updateReplenishment();
		const Object* horde = getObject();
		const AIUpdateInterface* hordeAI = horde->getAI();
		const PhysicsBehavior* physics = horde->getPhysics();
		const Coord3D* vel = physics ? physics->getVelocity() : nullptr;
		const Bool anchorStepped = vel && (vel->x != 0.0f || vel->y != 0.0f);
		const Bool anchorStopped = hordeAI && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
			const_cast<HordeAIUpdate*>(static_cast<const HordeAIUpdate*>(hordeAI))->hasStoppedAtPlainDestination();
		if (hordeAI && hordeAI->getModuleNameKey() == NAMEKEY("HordeAIUpdate") &&
			static_cast<const HordeAIUpdate*>(hordeAI)->isFollowingMeleeMembers())
			followMemberAtCenter();
		m_prevAnchorPos = *horde->getPosition();
		m_prevAnchorOrientation = horde->getOrientation();
		m_hasPrevAnchorPose = TRUE;
		m_prevAnchorMoving = hordeAI && hordeAI->isMoving() && !anchorStopped && anchorStepped;
	}
	return sleep;
}

void HordeContain::clientVisibleContainedFlashAsSelected()
{
	for (Object* member : getContainList())
	{
		TheGameLogic->flashDrawableAsSelected(member->getID());
	}
}

void BannerCarrierUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "MorphCondition", parseMorph, nullptr, offsetof(BannerCarrierUpdateModuleData, m_morphs) },
		{ "BannerMorphFX", INI::parseAsciiString, nullptr, offsetof(BannerCarrierUpdateModuleData, m_morphFX) },
		{ "UnitSpawnFX", INI::parseAsciiString, nullptr, offsetof(BannerCarrierUpdateModuleData, m_unitSpawnFX) },
		{ "UpgradeRequired", INI::parseAsciiString, nullptr, offsetof(BannerCarrierUpdateModuleData, m_upgradeRequired) },
		{ "IdleSpawnRate", INI::parseDurationUnsignedInt, nullptr, offsetof(BannerCarrierUpdateModuleData, m_idleSpawnRate) },
		{ "MeleeFreeUnitSpawnTime", INI::parseDurationUnsignedInt, nullptr, offsetof(BannerCarrierUpdateModuleData, m_meleeFreeUnitSpawnTime) },
		{ "DiedRespawnTime", INI::parseDurationUnsignedInt, nullptr, offsetof(BannerCarrierUpdateModuleData, m_diedRespawnTime) },
		{ "MeleeFreeBannerReSpawnTime", INI::parseDurationUnsignedInt, nullptr, offsetof(BannerCarrierUpdateModuleData, m_meleeFreeBannerRespawnTime) },
		{ "ScanHordeDistance", INI::parseReal, nullptr, offsetof(BannerCarrierUpdateModuleData, m_scanHordeDistance) },
		{ "ReplenishNearbyHorde", INI::parseBool, nullptr, offsetof(BannerCarrierUpdateModuleData, m_replenishNearbyHorde) },
		{ "ReplenishAllNearbyHordes", INI::parseBool, nullptr, offsetof(BannerCarrierUpdateModuleData, m_replenishAllNearbyHordes) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

void BannerCarrierUpdateModuleData::parseMorph(INI* ini, void*, void* store, const void*)
{
	Morph morph;
	while (const char* field = ini->getNextTokenOrNull(INI::getSepsColon()))
	{
		if (stricmp(field, "UnitType") == 0)
			morph.unitType = ini->getNextToken(INI::getSepsColon());
		else if (stricmp(field, "Locomotor") == 0)
			morph.locomotor = AIUpdateModuleData::findLocomotorSetType(ini->getNextToken(INI::getSepsColon()));
		else if (stricmp(field, "ModelState") == 0)
		{
			std::istringstream conditions(ini->getNextQuotedAsciiString().str());
			for (std::string name; conditions >> name; )
				morph.conditions.set(static_cast<ModelConditionFlagType>(INI::scanIndexList(name.c_str(), ModelConditionFlags::getBitNames())));
		}
		else
			throw INI_INVALID_DATA;
	}
	if (morph.unitType.isEmpty())
		throw INI_INVALID_DATA;
	static_cast<std::vector<Morph>*>(store)->push_back(std::move(morph));
}

BannerCarrierUpdate::BannerCarrierUpdate(Thing* thing, const ModuleData* data) : UpdateModule(thing, data)
{
}

BannerCarrierUpdate::~BannerCarrierUpdate() = default;

void BannerCarrierUpdate::crc(Xfer* xfer) { UpdateModule::crc(xfer); }
void BannerCarrierUpdate::xfer(Xfer* xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	const auto& morphs = getBannerCarrierUpdateModuleData()->m_morphs;
	Int morphIndex = -1;
	if (m_morph && !morphs.empty())
	{
		const auto offset = m_morph - morphs.data();
		if (offset >= 0 && static_cast<size_t>(offset) < morphs.size())
			morphIndex = static_cast<Int>(offset);
	}
	xfer->xferInt(&morphIndex);
	if (xfer->getXferMode() == XFER_LOAD)
		m_morph = (morphIndex >= 0 && static_cast<size_t>(morphIndex) < morphs.size()) ? &morphs[morphIndex] : nullptr;
}
void BannerCarrierUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	const auto* data = getBannerCarrierUpdateModuleData();
	if (data->m_replenishNearbyHorde && data->m_idleSpawnRate &&
		!getObject()->isEffectivelyDead() && friend_getNextCallFrame() == UPDATE_SLEEP_FOREVER)
		friend_setNextCallFrame(TheGameLogic->getFrame());
}

BannerCarrierUpdate* BannerCarrierUpdate::find(Object* carrier)
{
	static const NameKeyType key = NAMEKEY("BannerCarrierUpdate");
	return static_cast<BannerCarrierUpdate*>(carrier->findUpdateModule(key));
}

void BannerCarrierUpdate::applyMorph(const AsciiString& unitType)
{
	const auto& morphs = getBannerCarrierUpdateModuleData()->m_morphs;
	const auto found = std::find_if(morphs.begin(), morphs.end(), [&unitType](const auto& morph) {
		return morph.unitType.compareNoCase(unitType) == 0;
	});
	const auto* previous = m_morph;
	m_morph = found == morphs.end() ? nullptr : &*found;
	if (previous == m_morph)
		return;
	Object* carrier = getObject();
	if (previous)
		carrier->clearModelConditionFlags(previous->conditions);
	if (m_morph)
		carrier->setModelConditionFlags(m_morph->conditions);
	const Int locomotor = m_morph ? m_morph->locomotor : LOCOMOTORSET_INVALID;
	if (AIUpdateInterface* ai = carrier->getAI())
	{
		if (locomotor != LOCOMOTORSET_INVALID)
			ai->chooseLocomotorSet(static_cast<LocomotorSetType>(locomotor));
		else if (previous && previous->locomotor != LOCOMOTORSET_INVALID)
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	}
}

UpdateSleepTime BannerCarrierUpdate::update()
{
	Object* source = getObject();
	if (const auto* horde = HordeContain::get(source->getContainedBy()))
		applyMorph(horde->getBannerUnitType());

	const auto* data = getBannerCarrierUpdateModuleData();
	if (!data->m_replenishNearbyHorde || !data->m_idleSpawnRate || source->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (source->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || !bannerUpgradeComplete(source, *data))
		return UPDATE_SLEEP(data->m_idleSpawnRate);

	std::vector<ObjectID> eligible;
	{
		SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(source, data->m_scanHordeDistance, FROM_CENTER_2D);
		MemoryPoolObjectHolder hold(iter);
		const Player* owner = source->getControllingPlayer();
		for (Object* horde = iter->first(); horde; horde = iter->next())
			if (horde != source && HordeContain::get(horde) &&
				(source->getRelationship(horde) == ALLIES || owner == horde->getControllingPlayer()))
				eligible.push_back(horde->getID());
	}
	std::sort(eligible.begin(), eligible.end());

	const UnsignedInt frame = TheGameLogic->getFrame();
	for (ObjectID id : eligible)
	{
		auto* horde = const_cast<HordeContain*>(HordeContain::get(TheGameLogic->findObjectByID(id)));
		if (!horde || (horde->m_lastMeleeFrame && frame - horde->m_lastMeleeFrame < data->m_meleeFreeUnitSpawnTime))
			continue;
		if (Object* member = horde->replenishMember(*data))
		{
			if (RetailTestCommands::tracesCombat())
				std::fprintf(stderr, "TEST replenish frame=%u source=%s horde=%u member=%u\n", frame,
					source->getTemplate()->getName().str(), static_cast<unsigned>(id), static_cast<unsigned>(member->getID()));
			if (!data->m_replenishAllNearbyHordes)
				break;
		}
	}
	return UPDATE_SLEEP(data->m_idleSpawnRate);
}

void BannerCarrierUpdate::playMorphFX(const Object* horde) const
{
	const auto& name = getBannerCarrierUpdateModuleData()->m_morphFX;
	if (!TheFXListStore || name.isEmpty())
		return;
	const auto* fx = TheFXListStore->findFXList(name.str());
	const auto* formation = HordeContain::get(horde);
	Coord3D center = {};
	Int count = 0;
	if (formation)
		for (const Object* member : *formation->getContainedItemsList())
			if (!member->isEffectivelyDead() && !formation->isBannerCarrier(member))
			{
				center += *member->getPosition();
				++count;
			}
	if (count == 0)
	{
		TheGameLogic->playFXObj(fx, horde);
		return;
	}
	center.scale(1.0f / count);
	Matrix3D transform = *horde->getTransformMatrix();
	transform.Set_Translation(Vector3(center.x, center.y, center.z));
	TheGameLogic->playFXPos(fx, &center, &transform);
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

const RetailRegistryDump::Registration kDumpSlots(parserAddress(HordeContainModuleData::parseSlots), "int",
	[](const unsigned char*, const void*, const unsigned char* object) { return DecodedField{ std::to_string(reinterpret_cast<const HordeContainModuleData*>(object)->m_slotCapacity) }; });
}
