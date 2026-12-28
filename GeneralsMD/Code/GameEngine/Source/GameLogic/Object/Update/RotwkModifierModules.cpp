#include "PreRTS.h"

#include "GameLogic/AuraRange.h"
#include "GameLogic/QuarrelRules.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Module/RotwkModifierModules.h"

#include <cstdio>

#include "Common/AbilityRules.h"
#include "Common/AttributeModifierRules.h"
#include "Common/EmotionFearRules.h"
#include "Common/GameAudio.h"
#include "Common/Player.h"
#include "Common/PlayerTemplate.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/RotwkDuration.h"
#include "Common/ThingFactory.h"
#include "Common/ThingTemplate.h"
#include "Common/Upgrade.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameClient/FXList.h"
#include "GameClient/RetailEva.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/Damage.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/ExperienceTracker.h"
#include "GameLogic/FeatureFence.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRandomValue.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/StealthUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/LuaScriptEngine.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/WeaponNugget.h"
#include "WWMath/wwmath.h"

#include <algorithm>
#include <limits>
#include <utility>
#include "Common/RetailRegistryDump.h"

namespace
{
const char* const emotionTypes[] = {
	"TAUNT", "CHEER", "HERO_CHEER", "POINT", "FEAR", "UNCONTROLLABLE_FEAR", "TERROR", "DOOM",
	"ALERT", "QUARRELSOME", "OVERRIDE", "CHEER_FOR_ABOUT_TO_CRUSH", "BRACE_FOR_BEING_CRUSHED", nullptr
};

enum EmotionAI
{
	EMOTION_AI_NONE, EMOTION_AI_BACK_AWAY, EMOTION_AI_AVOID_SCARER, EMOTION_AI_IDLE,
	EMOTION_AI_RUN_AWAY_PANIC, EMOTION_AI_FACE_OBJECT, EMOTION_AI_QUARREL
};

const char* const emotionAINames[] = {
	"NONE", "BACK_AWAY", "AVOID_SCARER", "IDLE", "RUN_AWAY_PANIC", "FACE_OBJECT", "QUARREL", nullptr
};

struct EmotionNugget
{
	AsciiString m_name;
	ModelConditionFlags m_conditions;
	ModelConditionFlags m_clearConditions;
	const FXList* m_startFX = nullptr;
	const FXList* m_updateFX = nullptr;
	const FXList* m_endFX = nullptr;
	Int m_type = -1;
	Int m_ai = EMOTION_AI_NONE;
	UnsignedInt m_duration = 0;
	UnsignedInt m_inactive = 0;
	UnsignedInt m_inactiveSameObject = 0;
	UnsignedInt m_inactiveSameType = 0;
	UnsignedInt m_aiLock = 0;
	UnsignedInt m_modifierDelay = 0;
	Real m_enemyThreatLimit = -1.0f;
	Bool m_ignoreIdle = FALSE;
	Bool m_ignoreBusy = FALSE;
	Bool m_preventCommands = FALSE;
	Bool m_modifierWhileActive = FALSE;
};

std::vector<EmotionNugget> emotionNuggets;

const EmotionNugget* findEmotionNugget(const AsciiString& name)
{
	for (const auto& nugget : emotionNuggets)
		if (nugget.m_name.compareNoCase(name) == 0)
			return &nugget;
	return nullptr;
}

Int configuredEmotionType(const RetailEmotionEntry& entry, const EmotionNugget* nugget)
{
	if (entry.m_type >= 0 && entry.m_type != EMOTION_OVERRIDE)
		return entry.m_type;
	return nugget ? nugget->m_type : -1;
}

void applyEmotionConditions(Object* object, const ModelConditionFlags& clear, const ModelConditionFlags& set)
{
	object->clearAndSetModelConditionFlags(clear, set);
	if (const auto* horde = HordeContain::get(object))
		for (Object* member : *horde->getContainedItemsList())
			if (!member->isEffectivelyDead())
				member->clearAndSetModelConditionFlags(clear, set);
}

void parseEmotionDurationOverride(INI* ini, void*, void* store, const void*)
{
	UnsignedInt frames = 0;
	INI::parseDurationUnsignedInt(ini, nullptr, &frames, nullptr);
	*static_cast<Int*>(store) = static_cast<Int>(frames);
}

void parseEmotionEntry(INI* ini, void*, void* store, const void*)
{
	RetailEmotionEntry entry;
	const AsciiString first = ini->getNextAsciiString();
	if (const char* name = ini->getNextTokenOrNull())
	{
		entry.m_type = INI::scanIndexList(first.str(), emotionTypes);
		entry.m_name = name;
		static const FieldParse fields[] = {
			{ "Duration", parseEmotionDurationOverride, nullptr, offsetof(RetailEmotionEntry, m_duration) },
			{ "AILockDuration", parseEmotionDurationOverride, nullptr, offsetof(RetailEmotionEntry, m_aiLock) },
			{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(RetailEmotionEntry, m_modifier) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		ini->initFromINI(&entry, fields);
	}
	else
		entry.m_name = first;
	static_cast<std::vector<RetailEmotionEntry>*>(store)->push_back(std::move(entry));
}

Real squaredDistance(const Object* source, const Object* target)
{
	const Real dx = source->getPosition()->x - target->getPosition()->x;
	const Real dy = source->getPosition()->y - target->getPosition()->y;
	return dx * dx + dy * dy;
}

Bool matchesEmotionFilter(const SpecialPowerObjectFilter& filter, const Object* source, const Object* target)
{
	return (filter.m_rules || filter.m_includeKinds.any() || !filter.m_includeObjects.empty() ||
		filter.m_excludeKinds.any() || !filter.m_excludeObjects.empty()) && filter.matchesObject(source, target);
}

void parseCategoryMask(INI* ini, void*, void* store, const void*)
{
	UnsignedInt mask = 0;
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
	{
		const Int category = AttributeModifierRules::indexOf(AttributeModifierRules::categoryNames(), token);
		if (category < 0)
			throw INI_INVALID_DATA;
		mask |= AttributeModifierRules::categoryBit(category);
	}
	*static_cast<UnsignedInt*>(store) = mask;
}

void parseAuraFilter(INI* ini, void* instance, void*, const void*)
{
	auto* data = static_cast<AttributeModifierAuraUpdateModuleData*>(instance);
	SpecialPowerObjectFilter::parse(ini, nullptr, &data->m_objectFilter, nullptr);
	data->m_hasObjectFilter = TRUE;
}

void parseAllowFilter(INI* ini, void* instance, void*, const void*)
{
	auto* data = static_cast<PassiveAreaEffectBehaviorModuleData*>(instance);
	SpecialPowerObjectFilter::parse(ini, nullptr, &data->m_allowFilter, nullptr);
	data->m_hasAllowFilter = TRUE;
}

void parseNameAppend(INI* ini, void*, void* store, const void*)
{
	for (const char* token = ini->getNextTokenOrNull(); token; token = ini->getNextTokenOrNull())
		static_cast<std::vector<AsciiString>*>(store)->emplace_back(token);
}

UnsignedInt pulseDuration(Int list, UnsignedInt refreshFrames)
{
	const UnsignedInt listFrames = TheAttributeModifierStore ? TheAttributeModifierStore->def(list).durationFrames : 0;
	return listFrames > 0 ? listFrames : refreshFrames + 2;
}

Bool hasUpgradeNamed(const Object* obj, const AsciiString& name)
{
	const UpgradeTemplate* upgrade = TheUpgradeCenter ? TheUpgradeCenter->findUpgrade(name) : nullptr;
	if (!upgrade)
		return FALSE;
	if (obj->hasUpgrade(upgrade))
		return TRUE;
	const Player* player = obj->getControllingPlayer();
	return player && player->hasUpgradeComplete(upgrade);
}

Bool traces()
{
	return RetailTestCommands::tracesCombat();
}

Bool isEvil(const Object* obj)
{
	const Player* player = obj->getControllingPlayer();
	const PlayerTemplate* side = player ? player->getPlayerTemplate() : nullptr;
	return side && side->isEvil();
}

Int rankOf(const Object* obj)
{
	const ExperienceTracker* tracker = obj->getExperienceTracker();
	return tracker ? tracker->getRank() : 0;
}

Bool healedRecently(const BodyModuleInterface* body, UnsignedInt window)
{
	const UnsignedInt* last = body->getLastHealingTimestamp();
	return last && AttributeModifierRules::healedWithin(TheGameLogic->getFrame(), *last, window);
}

void setEnragedState(Object* object, Bool enabled)
{
	object->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_ENRAGED), enabled);
	if (enabled)
	{
		object->setWeaponSetFlag(WEAPONSET_ENRAGED);
		object->setModelConditionState(MODELCONDITION_WEAPONSET_ENRAGED);
	}
	else
	{
		object->clearWeaponSetFlag(WEAPONSET_ENRAGED);
		object->clearModelConditionState(MODELCONDITION_WEAPONSET_ENRAGED);
	}
	if (auto* ai = object->getAI())
		if (object->getTemplate()->findRotWKLocomotor(LOCOMOTORSET_ENRAGED) ||
			(object->getTemplate()->getDefaultOwningSide().compareNoCase("Civilian") == 0 &&
				object->getTemplate()->findRotWKLocomotor(LOCOMOTORSET_PANIC)))
			ai->chooseLocomotorSet(LOCOMOTORSET_NORMAL);
	if (traces())
		std::fprintf(stderr, "TEST enrage frame=%u object=%s active=%d\n",
			TheGameLogic->getFrame(), object->getTemplate()->getName().str(), enabled);
}
}

void EnragedBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "EnragedLifeTimer", INI::parseDurationUnsignedInt, nullptr, offsetof(EnragedBehaviorModuleData, m_life) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

EnragedBehavior::~EnragedBehavior() = default;

void EnragedBehavior::setEnraged(Bool enabled)
{
	Object* self = getObject();
	if (self->isEffectivelyDead())
		return;
	const UnsignedInt life = getEnragedBehaviorModuleData()->m_life;
	m_end = enabled && life ? TheGameLogic->getFrame() + life : 0;
	if (self->testStatus(OBJECT_STATUS_ENRAGED) != enabled)
		setEnragedState(self, enabled);
}

void EnragedBehavior::setScriptEnraged(Object& object, Bool enabled)
{
	if (object.isEffectivelyDead())
		return;
	auto* module = static_cast<EnragedBehavior*>(object.findUpdateModule(NAMEKEY("EnragedBehavior")));
	if (module)
		module->setEnraged(enabled);
	else if (object.testStatus(OBJECT_STATUS_ENRAGED) != enabled)
		setEnragedState(&object, enabled);
}

UpdateSleepTime EnragedBehavior::update()
{
	const Object* self = getObject();
	if (self->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (m_end && TheGameLogic->getFrame() >= m_end)
		setEnraged(FALSE);
	return UPDATE_SLEEP_NONE;
}

void EnragedBehavior::xferState(Xfer* xfer)
{
	xfer->xferUnsignedInt(&m_end);
	Bool legacyUserCondition = FALSE;
	Bool legacyFireCondition = FALSE;
	xfer->xferBool(&legacyUserCondition);
	xfer->xferBool(&legacyFireCondition);
}

void EnragedBehavior::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xferState(xfer);
}

void EnragedBehavior::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	xferState(xfer);
}

void EnragedBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void EntEnragedUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "HatedObjectFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(EntEnragedUpdateModuleData, m_hated) },
		{ "FriendlyDeadFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(EntEnragedUpdateModuleData, m_friendlyDead) },
		{ "EnragedSearchDistance", INI::parseReal, nullptr, offsetof(EntEnragedUpdateModuleData, m_radius) },
		{ "EnragedTime", INI::parseDurationUnsignedInt, nullptr, offsetof(EntEnragedUpdateModuleData, m_duration) },
		{ "TimeUntilCanRageAgain", INI::parseDurationUnsignedInt, nullptr, offsetof(EntEnragedUpdateModuleData, m_cooldown) },
		{ "EnragedTransitionTime", INI::parseDurationUnsignedInt, nullptr, offsetof(EntEnragedUpdateModuleData, m_transition) },
		{ "EnragedTransitionFX", INI::parseFXList, nullptr, offsetof(EntEnragedUpdateModuleData, m_transitionFX) },
		{ "EnragedOnBuffFX", INI::parseFXList, nullptr, offsetof(EntEnragedUpdateModuleData, m_onFX) },
		{ "EnragedOffBuffFX", INI::parseFXList, nullptr, offsetof(EntEnragedUpdateModuleData, m_offFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

EntEnragedUpdate::~EntEnragedUpdate() = default;

UpdateSleepTime EntEnragedUpdate::update()
{
	Object* self = getObject();
	if (self->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	const auto* data = getEntEnragedUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	const Bool burning = self->testStatus(OBJECT_STATUS_AFLAME);
	const Bool ignited = burning && !m_wasBurning;
	const Bool quenched = m_wasBurning && !burning;
	m_wasBurning = burning;
	if (m_end && (quenched || now >= m_end))
	{
		m_end = 0;
		m_cooldownEnd = now + data->m_cooldown;
		setEnragedState(self, FALSE);
		if (data->m_offFX)
			TheGameLogic->playFXObj(data->m_offFX, self);
	}
	if (m_end || quenched || (!ignited && (burning || now < m_cooldownEnd || data->m_radius <= 0.0f)))
		return UPDATE_SLEEP_NONE;

	Object* nearestThreat = nullptr;
	if (!ignited)
	{
		Bool friendlyLoss = FALSE;
		Real nearestDistance = data->m_radius * data->m_radius;
		SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), data->m_radius, FROM_CENTER_2D);
		MemoryPoolObjectHolder holder(iter);
		for (Object* other = iter->first(); other; other = iter->next())
		{
			if (other == self || other->isDestroyed())
				continue;
			if (other->isEffectivelyDead())
			{
				if (self->getRelationship(other) == ALLIES && matchesEmotionFilter(data->m_friendlyDead, self, other))
					friendlyLoss = TRUE;
				continue;
			}
			if (!matchesEmotionFilter(data->m_hated, self, other))
				continue;
			const Real distance = squaredDistance(self, other);
			if (distance < nearestDistance || (distance == nearestDistance && (!nearestThreat || other->getID() < nearestThreat->getID())))
			{
				nearestDistance = distance;
				nearestThreat = other;
			}
		}
		if (!nearestThreat && !friendlyLoss)
			return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND / 5);
	}

	m_end = now + std::max(data->m_duration, 1u);
	setEnragedState(self, TRUE);
	if (data->m_transition && !self->isDisabledByType(DISABLED_PARALYZED))
		self->setDisabledUntil(DISABLED_PARALYZED, now + data->m_transition);
	if (data->m_transitionFX)
		TheGameLogic->playFXObj(data->m_transitionFX, self);
	if (data->m_onFX)
		TheGameLogic->playFXObj(data->m_onFX, self);
	if (nearestThreat && self->getTemplate()->getDefaultOwningSide().compareNoCase("Civilian") == 0)
		if (auto* ai = self->getAI())
			ai->fleeFromFear(nearestThreat, data->m_duration, MODELCONDITION_EMOTION_TERROR);
	return UPDATE_SLEEP_NONE;
}

void EntEnragedUpdate::xferState(Xfer* xfer)
{
	xfer->xferUnsignedInt(&m_end);
	xfer->xferUnsignedInt(&m_cooldownEnd);
	xfer->xferBool(&m_wasBurning);
}

void EntEnragedUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xferState(xfer);
}

void EntEnragedUpdate::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	xferState(xfer);
}

void EntEnragedUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void OneRingPenaltyUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "SpecialObjectName", INI::parseAsciiString, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_specialObject) },
		{ "RingTimeBeforeSpawning", INI::parseDurationUnsignedInt, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_beforeSpawn) },
		{ "TimeSpentRoamingAround", INI::parseDurationUnsignedInt, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_roaming) },
		{ "TimeRingPowerSuppressed", INI::parseDurationUnsignedInt, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_suppression) },
		{ "TimeFrozenFromPenalty", INI::parseDurationUnsignedInt, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_freeze) },
		{ "StartingDistanceFromMe", INI::parseReal, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_distance) },
		{ "DiscoveredSound", INI::parseAsciiString, nullptr, offsetof(OneRingPenaltyUpdateModuleData, m_discoveredSound) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

OneRingPenaltyUpdate::~OneRingPenaltyUpdate() = default;

void OneRingPenaltyUpdate::clearEye()
{
	if (m_eye != INVALID_ID)
	{
		if (Object* eye = TheGameLogic->findObjectByID(m_eye))
			TheGameLogic->destroyObject(eye);
		m_eye = INVALID_ID;
	}
	m_eyeSince = 0;
}

void OneRingPenaltyUpdate::onDelete()
{
	clearEye();
}

DisabledMaskType OneRingPenaltyUpdate::getDisabledTypesToProcess() const
{
	DisabledMaskType allowed;
	allowed.flip();
	return allowed;
}

UpdateSleepTime OneRingPenaltyUpdate::update()
{
	Object* self = getObject();
	StealthUpdate* stealth = self->getStealth();
	const auto* data = getOneRingPenaltyUpdateModuleData();
	if (!stealth || self->isEffectivelyDead() || self->isDestroyed() ||
		!data->m_beforeSpawn || !data->m_roaming)
	{
		clearEye();
		return UPDATE_SLEEP_FOREVER;
	}
	if (!self->testWeaponSetFlag(WEAPONSET_ONE_RING_MODE))
	{
		m_wornSince = 0;
		clearEye();
		return UPDATE_SLEEP_NONE;
	}

	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_wornSince)
		m_wornSince = now;
	if (now - m_wornSince < data->m_beforeSpawn)
		return UPDATE_SLEEP_NONE;

	if (!m_eyeSince)
	{
		m_eyeSince = now;
		m_angle = GameLogicRandomValueReal(0.0f, 2.0f * PI);
		if (const ThingTemplate* type = TheThingFactory->findTemplate(data->m_specialObject, FALSE))
			if (Object* eye = TheThingFactory->newObject(type, self->getTeam()))
				m_eye = eye->getID();
		if (traces())
			std::fprintf(stderr, "TEST ring-penalty frame=%u spawned=%d\n", now, m_eye != INVALID_ID);
	}
	const UnsignedInt elapsed = now - m_eyeSince;
	if (elapsed >= data->m_roaming)
	{
		clearEye();
		stealth->suppressRing(now + data->m_suppression);
		if (data->m_freeze && !self->isDisabledByType(DISABLED_PARALYZED))
			self->setDisabledUntil(DISABLED_PARALYZED, now + data->m_freeze);
		if (TheAudio && data->m_discoveredSound.isNotEmpty())
		{
			AudioEventRTS sound(data->m_discoveredSound, self->getID());
			TheGameLogic->playSound(sound);
		}
		m_wornSince = 0;
		if (traces())
			std::fprintf(stderr, "TEST ring-penalty frame=%u suppressed=%u frozen=%u\n", now, data->m_suppression, data->m_freeze);
	}
	else if (Object* eye = TheGameLogic->findObjectByID(m_eye))
	{
		const Real progress = static_cast<Real>(elapsed) / data->m_roaming;
		const Real distance = data->m_distance * (1.0f - progress);
		const Real angle = m_angle + progress * (2.0f * PI);
		Coord3D point = *self->getPosition();
		point.x += distance * WWMath::CosTrig(angle);
		point.y += distance * WWMath::SinTrig(angle);
		point.z = TheTerrainLogic->getGroundHeight(point.x, point.y);
		eye->setPosition(&point);
	}
	return UPDATE_SLEEP_NONE;
}

void OneRingPenaltyUpdate::transferState(Xfer* xfer)
{
	xfer->xferObjectID(&m_eye);
	xfer->xferUnsignedInt(&m_wornSince);
	xfer->xferUnsignedInt(&m_eyeSince);
	xfer->xferReal(&m_angle);
}

void OneRingPenaltyUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	transferState(xfer);
}

void OneRingPenaltyUpdate::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	transferState(xfer);
}

void OneRingPenaltyUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void BloodthirstyUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "SacrificeFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(BloodthirstyUpdateModuleData, m_sacrificeFilter) },
		{ "NumToSacrifice", INI::parseInt, nullptr, offsetof(BloodthirstyUpdateModuleData, m_numToSacrifice) },
		{ "InitiateVoice", INI::parseAsciiString, nullptr, offsetof(BloodthirstyUpdateModuleData, m_initiateVoice) },
		{ "InitiateVoice2", INI::parseAsciiString, nullptr, offsetof(BloodthirstyUpdateModuleData, m_initiateVoice2) },
		{ "ExperienceModifier", INI::parseReal, nullptr, offsetof(BloodthirstyUpdateModuleData, m_experienceModifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

BloodthirstyUpdate::BloodthirstyUpdate(Thing* thing, const ModuleData* data) : UpdateModule(thing, data)
{
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

BloodthirstyUpdate::~BloodthirstyUpdate() = default;

BloodthirstyUpdate* BloodthirstyUpdate::find(const Object* source)
{
	if (!source)
		return nullptr;
	static const NameKeyType key = NAMEKEY("BloodthirstyUpdate");
	for (BehaviorModule** module = source->getBehaviorModules(); *module; ++module)
		if ((*module)->getModuleNameKey() == key)
			return static_cast<BloodthirstyUpdate*>(*module);
	return nullptr;
}

Bool BloodthirstyUpdate::canSacrifice(const Object* donor) const
{
	const Object* self = getObject();
	return donor && donor != self && !self->isEffectivelyDead() && !self->isDestroyed() &&
		!donor->isEffectivelyDead() && !donor->isDestroyed() &&
		!self->isDisabled() && !self->isContained() && !donor->isContained() &&
		donor->getControllingPlayer() == self->getControllingPlayer() &&
		HordeContain::get(self) && HordeContain::get(donor) && find(donor) &&
		getBloodthirstyUpdateModuleData()->m_sacrificeFilter.matchesObject(self, donor);
}

void BloodthirstyUpdate::orderSacrifice(Object* donor)
{
	if (!canSacrifice(donor))
		return;
	Object* self = getObject();
	auto* ai = self->getAI();
	if (!ai)
		return;
	m_donor = donor->getID();
	m_deadline = TheGameLogic->getFrame() + 15 * LOGICFRAMES_PER_SECOND;
	ai->aiMoveToPosition(donor->getPosition(), CMD_FROM_AI);
	setWakeFrame(self, UPDATE_SLEEP_NONE);
}

UpdateSleepTime BloodthirstyUpdate::update()
{
	Object* self = getObject();
	Object* donor = m_donor != INVALID_ID ? TheGameLogic->findObjectByID(m_donor) : nullptr;
	const auto* ai = self->getAI();
	if (!canSacrifice(donor) || !ai || ai->getLastCommandSource() != CMD_FROM_AI || TheGameLogic->getFrame() >= m_deadline)
	{
		m_donor = INVALID_ID;
		return UPDATE_SLEEP_FOREVER;
	}
	const Real range = self->getGeometryInfo().getBoundingCircleRadius() + donor->getGeometryInfo().getBoundingCircleRadius() + 10.0f;
	if (squaredDistance(self, donor) > range * range)
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND / 5);

	const auto* horde = HordeContain::get(donor);
	const auto* data = getBloodthirstyUpdateModuleData();
	const auto* contents = horde->getContainedItemsList();
	std::vector<Object*> members(contents->begin(), contents->end());
	std::sort(members.begin(), members.end(), [](const Object* a, const Object* b) { return a->getID() < b->getID(); });
	Int count = 0;
	Real experience = 0.0f;
	for (Object* member : members)
	{
		if (member->isEffectivelyDead() || member->isDestroyed() || member->isKindOf(KINDOF_BANNER))
			continue;
		const auto* tracker = member->getExperienceTracker();
		experience += tracker->getRetailExperience() +
			static_cast<Real>(ExperienceLevelStore::award(member, tracker->getRetailThreshold()));
		if (auto* lua = LuaScriptEngine::active())
			lua->dispatch(*member, "OnSlaughtered", self);
		member->kill(DAMAGE_UNRESISTABLE, DEATH_SLAUGHTERED);
		if (++count == data->m_numToSacrifice)
			break;
	}
	if (count > 0)
	{
		self->getExperienceTracker()->addRetailExperience(experience * data->m_experienceModifier, FALSE);
		const AsciiString& voice = data->m_initiateVoice.isNotEmpty() ? data->m_initiateVoice : data->m_initiateVoice2;
		if (voice.startsWith("EVA:"))
			RetailEva::queue(self->getControllingPlayer(), AsciiString(voice.str() + 4));
		else if (TheAudio && voice.isNotEmpty())
		{
			AudioEventRTS event(voice);
			event.setObjectID(self->getID());
			TheGameLogic->playSound(event);
		}
		if (traces())
			std::fprintf(stderr, "TEST bloodthirsty frame=%u recipient=%u donor=%u members=%d experience=%.1f\n",
				TheGameLogic->getFrame(), unsigned(self->getID()), unsigned(donor->getID()), count, experience * data->m_experienceModifier);
	}
	m_donor = INVALID_ID;
	return UPDATE_SLEEP_FOREVER;
}

void BloodthirstyUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferObjectID(&m_donor);
	xfer->xferUnsignedInt(&m_deadline);
}

void BloodthirstyUpdate::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	xfer->xferObjectID(&m_donor);
	xfer->xferUnsignedInt(&m_deadline);
}

void BloodthirstyUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void EmotionTrackerUpdate::clearEmotionNuggets()
{
	emotionNuggets.clear();
}

void EmotionTrackerUpdate::parseEmotionType(INI* ini, void* instance, void* store, const void*)
{
	INI::parseIndexList(ini, instance, store, emotionTypes);
}

void EmotionTrackerUpdate::parseEmotionNugget(INI* ini)
{
	static const FieldParse fields[] = {
		{ "Type", INI::parseIndexList, emotionTypes, offsetof(EmotionNugget, m_type) },
		{ "AIState", INI::parseIndexList, emotionAINames, offsetof(EmotionNugget, m_ai) },
		{ "Duration", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_duration) },
		{ "InactiveDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_inactive) },
		{ "InactiveDurationSameObject", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_inactiveSameObject) },
		{ "InactiveDurationSameType", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_inactiveSameType) },
		{ "AILockDuration", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_aiLock) },
		{ "AttributeStartDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionNugget, m_modifierDelay) },
		{ "OnlyIfEnemyThreatBelow", INI::parseReal, nullptr, offsetof(EmotionNugget, m_enemyThreatLimit) },
		{ "ModelConditions", ModelConditionFlags::parseFromINI, nullptr, offsetof(EmotionNugget, m_conditions) },
		{ "ModelConditionsClear", ModelConditionFlags::parseFromINI, nullptr, offsetof(EmotionNugget, m_clearConditions) },
		{ "IgnoreIfUnitIdle", INI::parseBool, nullptr, offsetof(EmotionNugget, m_ignoreIdle) },
		{ "IgnoreIfUnitBusy", INI::parseBool, nullptr, offsetof(EmotionNugget, m_ignoreBusy) },
		{ "PreventPlayerCommands", INI::parseBool, nullptr, offsetof(EmotionNugget, m_preventCommands) },
		{ "AttributeModifierWhileEmotionActive", INI::parseBool, nullptr, offsetof(EmotionNugget, m_modifierWhileActive) },
		{ "StartFXList", INI::parseFXList, nullptr, offsetof(EmotionNugget, m_startFX) },
		{ "UpdateFXList", INI::parseFXList, nullptr, offsetof(EmotionNugget, m_updateFX) },
		{ "EndFXList", INI::parseFXList, nullptr, offsetof(EmotionNugget, m_endFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	EmotionNugget nugget;
	nugget.m_name = ini->getNextAsciiString();
	ini->initFromINI(&nugget, fields);
	for (auto& previous : emotionNuggets)
		if (previous.m_name.compareNoCase(nugget.m_name) == 0)
		{
			previous = std::move(nugget);
			return;
		}
	emotionNuggets.push_back(std::move(nugget));
}

void EmotionTrackerUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "AddEmotion", parseEmotionEntry, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_emotions) },
		{ "AfraidOf", SpecialPowerObjectFilter::parse, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_afraidOf) },
		{ "AlwaysAfraidOf", SpecialPowerObjectFilter::parse, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_alwaysAfraidOf) },
		{ "PointAt", SpecialPowerObjectFilter::parse, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_pointAt) },
		{ "TauntAndPointExcluded", SpecialPowerObjectFilter::parse, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_tauntExcluded) },
		{ "TauntAndPointDistance", INI::parseReal, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_tauntRadius) },
		{ "TauntAndPointUpdateDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_tauntInterval) },
		{ "FearScanDistance", INI::parseReal, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_fearRadius) },
		{ "HeroScanDistance", INI::parseReal, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_heroRadius) },
		{ "ImmuneToFearLevel", INI::parseInt, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_immuneRank) },
		{ "IgnoreVeterancy", INI::parseBool, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_ignoreVeterancy) },
		{ "QuarrelProbability", INI::parsePercentToReal, nullptr, offsetof(EmotionTrackerUpdateModuleData, m_quarrelChance) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

EmotionTrackerUpdate::~EmotionTrackerUpdate() = default;

void EmotionTrackerUpdate::finishEmotion()
{
	Object* self = getObject();
	if (std::exchange(m_scriptedFearLockUntil, 0u))
		if (auto* ai = self->getAI())
			ai->endEmotionFear();
	const auto& entry = getEmotionTrackerUpdateModuleData()->m_emotions[m_activeEntry];
	if (const auto* nugget = findEmotionNugget(entry.m_name))
	{
		if (nugget->m_modifierWhileActive && entry.m_modifier.isNotEmpty())
			AttributeModifiers::remove(self, entry.m_modifier, AttributeModifiers::ownerOf(self, getModuleTagNameKey()));
		if (nugget->m_endFX && !self->isEffectivelyDead())
			TheGameLogic->playFXObj(nugget->m_endFX, self);
	}
	applyEmotionConditions(self, m_appliedConditions, {});
	m_appliedConditions.clear();
	m_activeEntry = -1;
	m_modifierFrame = 0;
	m_forced = FALSE;
	m_quarrelCenter = INVALID_ID;
	m_quarrelPartner = INVALID_ID;
}

UpdateSleepTime EmotionTrackerUpdate::update()
{
	Object* self = getObject();
	const auto* data = getEmotionTrackerUpdateModuleData();
	const UnsignedInt promotionEmotions = std::exchange(m_promotionEmotions, 0);
	if (data->m_emotions.empty() || emotionNuggets.empty() || self->isDestroyed())
		return UPDATE_SLEEP_FOREVER;

	const UnsignedInt now = TheGameLogic->getFrame();
	if (m_pendingForcedType >= 0)
	{
		const auto type = static_cast<EmotionType>(m_pendingForcedType);
		m_pendingForcedType = -1;
		m_forced = now < m_endFrame && !self->getContainedBy() && !self->isEffectivelyDead() &&
			startEmotion(type, nullptr, -1.0f, m_endFrame - now);
	}
	else if (promotionEmotions && !self->isEffectivelyDead())
	{
		for (const auto& entry : data->m_emotions)
		{
			const auto* nugget = findEmotionNugget(entry.m_name);
			const Int type = configuredEmotionType(entry, nugget);
			if (type >= 0 && (promotionEmotions & (1u << type)) &&
				startEmotion(static_cast<EmotionType>(type), nullptr, -1.0f))
				break;
		}
	}
	const decltype(m_pendingScriptedFear) noFear{INVALID_ID, INVALID_ID, INVALID_ID};
	auto pendingFear = std::exchange(m_pendingScriptedFear, noFear);
	if (pendingFear != noFear && !self->getContainedBy() && !self->isEffectivelyDead())
	{
		for (const auto& entry : data->m_emotions)
		{
			const Int type = configuredEmotionType(entry, findEmotionNugget(entry.m_name));
			if (type < EMOTION_FEAR || type > EMOTION_TERROR)
				continue;
			const ObjectID sourceID = std::exchange(pendingFear[type - EMOTION_FEAR], INVALID_ID);
			const Object* source = sourceID == INVALID_ID ? nullptr : TheGameLogic->findObjectByID(sourceID);
			if (source && !source->isEffectivelyDead() && startEmotion(static_cast<EmotionType>(type), source, -1.0f, 0, 0, TRUE))
				break;
		}
	}
	if (m_activeEntry >= 0)
	{
		if (now >= m_endFrame || self->isEffectivelyDead())
			finishEmotion();
		else
		{
			if (m_modifierFrame && m_modifierFrame <= now)
			{
				const auto& entry = data->m_emotions[m_activeEntry];
				const auto* nugget = findEmotionNugget(entry.m_name);
				if (nugget && nugget->m_modifierWhileActive)
					AttributeModifiers::apply(self, entry.m_modifier, m_endFrame - now, 0, AttributeModifiers::ownerOf(self, getModuleTagNameKey()));
				else
					AttributeModifiers::apply(self, entry.m_modifier);
				m_modifierFrame = 0;
			}
			return UPDATE_SLEEP(m_modifierFrame ? std::min(m_endFrame, m_modifierFrame) - now : m_endFrame - now);
		}
	}

	const Real range = std::max({data->m_tauntRadius, data->m_fearRadius, data->m_heroRadius});
	if (self->isEffectivelyDead() || range <= 0.0f)
		return UPDATE_SLEEP_FOREVER;
	const UnsignedInt interval = std::max(data->m_tauntInterval, UnsignedInt(LOGICFRAMES_PER_SECOND / 5));
	if (m_recheckFrame > now)
		return UPDATE_SLEEP(m_recheckFrame - now);

	Object* anchor = HordeContain::getAnchor(self);
	Object* subject = anchor ? anchor : self;
	const HordeContain* group = data->m_quarrelChance > 0.0f ? HordeContain::get(self) : nullptr;
	const auto mayQuarrel = [&]
	{
		if (data->m_quarrelChance <= 0.0f)
			return false;
		if (!group)
			return !subject->getAI() || subject->getAI()->isIdle();
		const auto* horde = static_cast<const HordeAIUpdate*>(self->findUpdateModule(NAMEKEY("HordeAIUpdate")));
		return horde && horde->isAtRest() && !self->getContainedBy() &&
			now >= group->getPayloadFrame() + QuarrelRules::kFirstQuarrelFrames;
	};
	const auto quarrels = [&](Real threat)
	{
		return mayQuarrel() && GameLogicRandomValueReal(0.0f, 1.0f) < data->m_quarrelChance &&
			startEmotion(EMOTION_QUARRELSOME, nullptr, threat);
	};
	if (group && m_scanFrame > now)
	{
		if (quarrels(-1.0f))
			return UPDATE_SLEEP(m_endFrame - now);
		return UPDATE_SLEEP_NONE;
	}
	m_scanFrame = now + interval;
	const Bool veteranImmune = EmotionFearRules::veteranFearImmune(data->m_ignoreVeterancy, data->m_immuneRank, rankOf(subject));
	Real enemyThreat = 0.0f;
	Object* fearSource = nullptr;
	Object* terrorSource = nullptr;
	Object* pointTarget = nullptr;
	Object* tauntTarget = nullptr;
	Object* heroTarget = nullptr;
	const auto closer = [&](Object*& nearest, Object* candidate, Real distance)
	{
		const Real bestDistance = nearest ? squaredDistance(self, nearest) : range * range;
		if (!nearest || distance < bestDistance || (distance == bestDistance && candidate->getID() < nearest->getID()))
			nearest = candidate;
	};
	SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), range, FROM_CENTER_2D);
	MemoryPoolObjectHolder holder(iter);
	for (Object* target = iter->first(); target; target = iter->next())
	{
		if (target == self || target->isEffectivelyDead() || target->isDestroyed())
			continue;
		const auto relationship = self->getRelationship(target);
		const Real distance = squaredDistance(self, target);
		if (relationship == ALLIES && target->isKindOf(KINDOF_HERO) && distance <= data->m_heroRadius * data->m_heroRadius)
			closer(heroTarget, target, distance);
		if (relationship != ENEMIES)
			continue;
		enemyThreat = std::max(enemyThreat, target->getTemplate()->getRotWKObjectData().threatLevel);
		if (distance <= data->m_fearRadius * data->m_fearRadius)
		{
			if (matchesEmotionFilter(data->m_alwaysAfraidOf, self, target))
				closer(terrorSource, target, distance);
			if (!veteranImmune && matchesEmotionFilter(data->m_afraidOf, self, target))
				closer(fearSource, target, distance);
		}
		if (distance <= data->m_tauntRadius * data->m_tauntRadius &&
			!matchesEmotionFilter(data->m_tauntExcluded, self, target))
		{
			if (matchesEmotionFilter(data->m_pointAt, self, target))
				closer(pointTarget, target, distance);
			else if (target->isKindOf(KINDOF_INFANTRY) || target->isKindOf(KINDOF_CAVALRY) || target->isKindOf(KINDOF_MONSTER))
				closer(tauntTarget, target, distance);
		}
	}

	struct Opportunity { Int type; const Object* source; };
	const Opportunity opportunities[] = {
		{EMOTION_TERROR, terrorSource}, {EMOTION_FEAR, fearSource},
		{EMOTION_POINT, pointTarget}, {EMOTION_TAUNT, tauntTarget}, {EMOTION_HERO_CHEER, heroTarget}
	};
	for (const auto& opportunity : opportunities)
	{
		if (!opportunity.source)
			continue;
		if (startEmotion(static_cast<EmotionType>(opportunity.type), opportunity.source, enemyThreat))
			return UPDATE_SLEEP(m_modifierFrame ? std::max(1u, m_modifierFrame - now) : m_endFrame - now);
	}
	if (quarrels(enemyThreat))
		return UPDATE_SLEEP(m_endFrame - now);
	if (group)
		return UPDATE_SLEEP_NONE;
	return UPDATE_SLEEP(interval);
}

Bool EmotionTrackerUpdate::activeIsQuarrel() const
{
	if (m_activeEntry < 0)
		return FALSE;
	const auto& entry = getEmotionTrackerUpdateModuleData()->m_emotions[m_activeEntry];
	return configuredEmotionType(entry, findEmotionNugget(entry.m_name)) == EMOTION_QUARRELSOME;
}

void EmotionTrackerUpdate::validateQuarrel(Object* horde)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(horde->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	const auto livingMember = [horde](ObjectID id)
	{
		const Object* member = TheGameLogic->findObjectByID(id);
		return member && !member->isEffectivelyDead() && member->getContainedBy() == horde;
	};
	if (tracker && QuarrelRules::lostParticipant(tracker->m_quarrelCenter, tracker->m_quarrelPartner, livingMember))
		endQuarrel(horde);
}

Bool EmotionTrackerUpdate::isQuarrelling(const Object* object)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	return tracker && tracker->activeIsQuarrel() &&
		QuarrelRules::hasRing(tracker->m_quarrelCenter, tracker->m_quarrelPartner);
}

ObjectID EmotionTrackerUpdate::quarrelFacing(const Object* horde, ObjectID member)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(horde->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	if (!tracker || !tracker->activeIsQuarrel() ||
		!QuarrelRules::hasRing(tracker->m_quarrelCenter, tracker->m_quarrelPartner))
		return INVALID_ID;
	return member == tracker->m_quarrelCenter ? tracker->m_quarrelPartner : tracker->m_quarrelCenter;
}

void EmotionTrackerUpdate::endQuarrel(Object* object)
{
	auto* tracker = static_cast<EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	if (!tracker || !tracker->activeIsQuarrel())
		return;
	const auto* data = tracker->getEmotionTrackerUpdateModuleData();
	const auto* nugget = findEmotionNugget(data->m_emotions[tracker->m_activeEntry].m_name);
	const UnsignedInt now = TheGameLogic->getFrame();
	tracker->m_recheckFrame = now + std::max({std::max(data->m_tauntInterval, 1u),
		nugget->m_inactive, nugget->m_inactiveSameObject, nugget->m_inactiveSameType});
	tracker->m_endFrame = now;
	tracker->finishEmotion();
	tracker->setWakeFrame(object, UPDATE_SLEEP_NONE);
}

Bool EmotionTrackerUpdate::signal(Object* victim, EmotionType type, const Object* source, Bool radiated)
{
	if (!victim || victim->isEffectivelyDead() || victim->isDestroyed())
		return FALSE;
	auto* tracker = static_cast<EmotionTrackerUpdate*>(victim->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	if (!tracker || (tracker->m_forced && TheGameLogic->getFrame() < tracker->m_endFrame) ||
		!tracker->startEmotion(type, source, -1.0f, 0, 0, FALSE, radiated))
		return FALSE;
	tracker->setWakeFrame(victim, UPDATE_SLEEP_NONE);
	return TRUE;
}

void EmotionTrackerUpdate::queuePromotionEmotion(Object* object, const AsciiString& name)
{
	while (Object* anchor = HordeContain::getAnchor(object))
		object = anchor;
	static const NameKeyType emotionKey = NAMEKEY("EmotionTrackerUpdate");
	auto* tracker = static_cast<EmotionTrackerUpdate*>(object->findUpdateModule(emotionKey));
	if (!tracker || object->isEffectivelyDead() || object->isDestroyed())
		return;
	for (Int type = 0; emotionTypes[type]; ++type)
	{
		if (name.compareNoCase(emotionTypes[type]) != 0)
			continue;
		tracker->m_promotionEmotions |= 1u << type;
		tracker->setWakeFrame(object, UPDATE_SLEEP_NONE);
		return;
	}
}

void EmotionTrackerUpdate::force(Object* victim, Int type, Real seconds)
{
	if (type < EMOTION_TAUNT || type > EMOTION_PRE_CRUSH || !std::isfinite(seconds) || seconds <= 0.0f)
		return;

	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt maxTicks = std::numeric_limits<UnsignedInt>::max() - now;
	const Real ticks = seconds * RotwkDuration::FRAMES_PER_SECOND;
	if (ticks >= static_cast<Real>(maxTicks))
		return;
	const UnsignedInt duration = static_cast<UnsignedInt>(WWMath::Ceil(ticks));
	for (Object* object = victim; object; object = object->getContainedBy())
	{
		auto* tracker = static_cast<EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
		if (!tracker)
			continue;
		if (object->isEffectivelyDead() || object->isDestroyed())
			return;
		if (tracker->m_activeEntry >= 0)
			tracker->finishEmotion();
		tracker->m_pendingForcedType = type;
		tracker->m_endFrame = now + duration;
		tracker->m_forced = TRUE;
		tracker->setWakeFrame(object, UPDATE_SLEEP_NONE);
		return;
	}
}

Bool EmotionTrackerUpdate::signalWeaponEmotion(Object* victim, EmotionType type, const Object* source, UnsignedInt duration)
{
	for (; victim && !victim->isEffectivelyDead() && !victim->isDestroyed(); victim = victim->getContainedBy())
	{
		auto* tracker = static_cast<EmotionTrackerUpdate*>(victim->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
		if (!tracker)
			continue;
		if (!tracker->startEmotion(type, source, -1.0f, 0, duration))
			return FALSE;
		tracker->setWakeFrame(victim, UPDATE_SLEEP_NONE);
		return TRUE;
	}
	return FALSE;
}

void EmotionTrackerUpdate::requestScriptedFear(Object* victim, EmotionType type, const Object* source)
{
	if (!victim || !source || type < EMOTION_FEAR || type > EMOTION_TERROR)
		return;
	while (Object* container = victim->getContainedBy())
		victim = container;
	if (victim->isEffectivelyDead() || victim->isDestroyed())
		return;
	if (auto* tracker = static_cast<EmotionTrackerUpdate*>(victim->findUpdateModule(NAMEKEY("EmotionTrackerUpdate"))))
	{
		tracker->m_pendingScriptedFear[type - EMOTION_FEAR] = source->getID();
		tracker->setWakeFrame(victim, UPDATE_SLEEP_NONE);
	}
}

Bool EmotionTrackerUpdate::canSufferFear(const Object* object)
{
	if (!object || object->isEffectivelyDead() || object->isDestroyed())
		return FALSE;
	const Real resistance = AttributeModifiers::value(object, AttributeModifierRules::RESIST_FEAR);
	const Bool resisted = resistance != 0.0f && GameLogicRandomValue(0, 1) <= resistance;
	return !resisted && !object->testStatus(OBJECT_STATUS_RAMPAGING);
}

Bool EmotionTrackerUpdate::blocksOrders(const Object* object)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	return tracker && TheGameLogic->getFrame() < tracker->m_scriptedFearLockUntil;
}

void EmotionTrackerUpdate::interruptScriptedFear(Object* object)
{
	auto* tracker = static_cast<EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	if (tracker && tracker->m_activeEntry >= 0 && tracker->m_scriptedFearLockUntil)
		tracker->finishEmotion();
}

Bool EmotionTrackerUpdate::blocksPlayerCommands(const Object* object)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	if (!tracker || tracker->m_activeEntry < 0 || TheGameLogic->getFrame() >= tracker->m_endFrame)
		return FALSE;
	const auto& entry = tracker->getEmotionTrackerUpdateModuleData()->m_emotions[tracker->m_activeEntry];
	const auto* nugget = findEmotionNugget(entry.m_name);
	return nugget && nugget->m_preventCommands;
}

Bool EmotionTrackerUpdate::ownsCrushBraceCondition(const Object* object)
{
	const auto* tracker = static_cast<const EmotionTrackerUpdate*>(object->findUpdateModule(NAMEKEY("EmotionTrackerUpdate")));
	return tracker && tracker->m_activeEntry >= 0 && TheGameLogic->getFrame() < tracker->m_endFrame &&
		tracker->m_appliedConditions.test(MODELCONDITION_EMOTION_BRACE_FOR_BEING_CRUSHED);
}

static Bool anyMemberTargetsEnemy(const Object* horde)
{
	const HordeContain* contain = HordeContain::get(horde);
	if (!contain)
		return FALSE;
	for (const Object* member : *contain->getContainedItemsList())
	{
		if (member->isEffectivelyDead())
			continue;
		const AIUpdateInterface* memberAI = member->getAI();
		const Object* victim = memberAI ? memberAI->getGoalObject() : nullptr;
		if (victim && !victim->isEffectivelyDead() && member->getRelationship(victim) == ENEMIES)
			return TRUE;
	}
	return FALSE;
}

static Int emotionPriority(Int type)
{
	switch (type)
	{
		case EMOTION_DOOM:
		case EMOTION_BRACE:
		case EMOTION_UNCONTROLLABLE_FEAR:
			return 3;
		case EMOTION_TERROR:
		case EMOTION_FEAR:
			return 2;
		case EMOTION_ALERT:
		case EMOTION_CHEER:
		case EMOTION_PRE_CRUSH:
			return 1;
		default:
			return 0;
	}
}

Bool EmotionTrackerUpdate::startEmotion(EmotionType type, const Object* source, Real enemyThreat, UnsignedInt forcedDuration,
	UnsignedInt weaponDuration, Bool scriptedFear, Bool radiated)
{
	Object* self = getObject();
	const auto* data = getEmotionTrackerUpdateModuleData();
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!weaponDuration && m_activeEntry >= 0 && now < m_endFrame)
	{
		const auto& active = data->m_emotions[m_activeEntry];
		const auto* current = findEmotionNugget(active.m_name);
		const Int activeType = configuredEmotionType(active, current);
		if (type == EMOTION_BRACE && activeType == EMOTION_BRACE)
			return TRUE;
		if (emotionPriority(type) <= emotionPriority(activeType))
			return FALSE;
	}
	else if (!forcedDuration && !weaponDuration && now < m_recheckFrame && emotionPriority(type) < 2)
		return FALSE;

	Object* anchor = HordeContain::getAnchor(self);
	Object* subject = anchor ? anchor : self;
	auto* ai = subject->getAI();
	const Bool idle = !ai || ai->isIdle();
	const UnsignedInt interval = std::max(data->m_tauntInterval, 1u);
	if (scriptedFear)
	{
		const Int resistance = type == EMOTION_TERROR ? AttributeModifierRules::RESIST_TERROR : AttributeModifierRules::RESIST_FEAR;
		if (AttributeModifiers::value(subject, resistance) >= 0.5f || subject->testStatus(OBJECT_STATUS_RAMPAGING) ||
			EmotionFearRules::veteranFearImmune(data->m_ignoreVeterancy, data->m_immuneRank, rankOf(subject)))
			return FALSE;
	}
	else if (!EmotionFearRules::fearSignalAllowed(type == EMOTION_FEAR, forcedDuration != 0,
		data->m_ignoreVeterancy, data->m_immuneRank, rankOf(subject)))
		return FALSE;
	for (Int index = 0; index < static_cast<Int>(data->m_emotions.size()); ++index)
	{
		const auto& entry = data->m_emotions[index];
		const auto* nugget = findEmotionNugget(entry.m_name);
		if (!nugget)
			continue;
		const Int configured = configuredEmotionType(entry, nugget);
		if (configured != type || (!forcedDuration && ((idle && nugget->m_ignoreIdle) || (!idle && nugget->m_ignoreBusy))))
			continue;
		if (!forcedDuration && nugget->m_enemyThreatLimit >= 0.0f && enemyThreat < 0.0f)
		{
			enemyThreat = 0.0f;
			const Real radius = std::max({data->m_tauntRadius, data->m_fearRadius, data->m_heroRadius});
			if (radius > 0.0f)
			{
				SimpleObjectIterator* scan = ThePartitionManager->iterateObjectsInRange(self->getPosition(), radius, FROM_CENTER_2D);
				MemoryPoolObjectHolder holder(scan);
				for (Object* other = scan->first(); other; other = scan->next())
					if (!other->isEffectivelyDead() && self->getRelationship(other) == ENEMIES)
						enemyThreat = std::max(enemyThreat, other->getTemplate()->getRotWKObjectData().threatLevel);
			}
		}
		if (!forcedDuration && nugget->m_enemyThreatLimit >= 0.0f && enemyThreat >= nugget->m_enemyThreatLimit)
			continue;

		const UnsignedInt aiLock = entry.m_aiLock >= 0 ? static_cast<UnsignedInt>(entry.m_aiLock) : nugget->m_aiLock;
		UnsignedInt duration = entry.m_duration >= 0 ? static_cast<UnsignedInt>(entry.m_duration) : nugget->m_duration;
		const Bool retreat = nugget->m_ai == EMOTION_AI_BACK_AWAY || nugget->m_ai == EMOTION_AI_RUN_AWAY_PANIC;
		if (weaponDuration)
			duration = weaponDuration;
		else if (!duration)
			duration = scriptedFear ? 1u : std::max(aiLock, interval);
		if (forcedDuration)
			duration = forcedDuration;
		else if (!scriptedFear && (type == EMOTION_FEAR || type == EMOTION_TERROR || type == EMOTION_UNCONTROLLABLE_FEAR))
		{
			const Int resistance = type == EMOTION_TERROR ? AttributeModifierRules::RESIST_TERROR : AttributeModifierRules::RESIST_FEAR;
			const Real resistanceValue = AttributeModifiers::value(subject, resistance);
			const Real scale = EmotionFearRules::fearDurationScale(resistanceValue);
			const UnsignedInt movementDuration = aiLock && !weaponDuration ? aiLock : duration;
			duration = EmotionFearRules::scaledFearDuration(duration, resistanceValue);
			if (!duration)
				continue;
			const auto* hordeAI = dynamic_cast<const HordeAIUpdate*>(ai);
			const Bool marchLeftAlone = EmotionFearRules::radiatedFearLeavesMarchAlone(radiated, type == EMOTION_FEAR,
				nugget->m_ai == EMOTION_AI_AVOID_SCARER, hordeAI != nullptr,
				hordeAI && hordeAI->isOnAttackMoveOrder(), hordeAI && hordeAI->isMoving(),
				hordeAI && anyMemberTargetsEnemy(self));
			if (marchLeftAlone && !anchor && source)
				return FALSE;
			if (ai && !anchor && source && (retreat || nugget->m_ai == EMOTION_AI_AVOID_SCARER))
				ai->fleeFromFear(source, movementDuration,
					type == EMOTION_TERROR ? MODELCONDITION_EMOTION_TERROR :
					(type == EMOTION_UNCONTROLLABLE_FEAR ? MODELCONDITION_EMOTION_UNCONTROLLABLY_AFRAID : MODELCONDITION_EMOTION_AFRAID),
					scale, nugget->m_ai == EMOTION_AI_BACK_AWAY);
		}
		if (m_activeEntry >= 0)
			finishEmotion();
		if (ai && !anchor)
		{
			const UnsignedInt lock = aiLock ? std::min(aiLock, duration) : duration;
			const Bool temporaryAction = source && (nugget->m_ai == EMOTION_AI_IDLE || (scriptedFear && retreat));
			if (temporaryAction)
			{
				AIUpdateInterface::EmotionHold hold = AIUpdateInterface::EMOTION_HOLD_IDLE;
				if (nugget->m_ai == EMOTION_AI_RUN_AWAY_PANIC)
					hold = AIUpdateInterface::EMOTION_HOLD_PANIC;
				else if (nugget->m_ai == EMOTION_AI_BACK_AWAY)
					hold = type == EMOTION_UNCONTROLLABLE_FEAR ?
						AIUpdateInterface::EMOTION_HOLD_UNCONTROLLABLE_COWER : AIUpdateInterface::EMOTION_HOLD_COWER;
				ai->startEmotionFear(*source, duration, lock, hold);
			}
			else if (nugget->m_ai == EMOTION_AI_IDLE)
				ai->aiIdle(CMD_FROM_AI);
			if (temporaryAction || (scriptedFear && (retreat || nugget->m_ai == EMOTION_AI_IDLE)))
				m_scriptedFearLockUntil = now + lock;
		}
		if (type == EMOTION_BRACE && self->getAI())
			self->getAI()->clearCrushBrace();
		m_activeEntry = index;
		m_endFrame = now + duration;
		m_recheckFrame = m_endFrame + std::max({interval, nugget->m_inactive, nugget->m_inactiveSameObject, nugget->m_inactiveSameType});
		m_appliedConditions = nugget->m_conditions;
		m_appliedConditions.clear(self->getLogicModelConditions());
		applyEmotionConditions(self, nugget->m_clearConditions, nugget->m_conditions);
		if (nugget->m_startFX)
			TheGameLogic->playFXObj(nugget->m_startFX, self);
		if (type == EMOTION_QUARRELSOME)
			if (auto* horde = const_cast<HordeContain*>(HordeContain::get(self)))
				horde->startQuarrel(m_quarrelCenter, m_quarrelPartner);
		if (entry.m_modifier.isNotEmpty() && nugget->m_modifierDelay < duration)
			m_modifierFrame = std::max(1u, now + nugget->m_modifierDelay);
		if (traces())
			std::fprintf(stderr, "TEST emotion frame=%u unit=%s type=%s source=%s duration=%u\n",
				now, self->getTemplate()->getName().str(), emotionTypes[type],
				source ? source->getTemplate()->getName().str() : "-", duration);
		return TRUE;
	}
	return FALSE;
}

void EmotionTrackerUpdate::xferEmotionState(Xfer* xfer)
{
	xfer->xferInt(&m_activeEntry);
	xfer->xferUnsignedInt(&m_endFrame);
	xfer->xferUnsignedInt(&m_recheckFrame);
	xfer->xferUnsignedInt(&m_modifierFrame);
	xfer->xferUnsignedInt(&m_scanFrame);
	xfer->xferObjectID(&m_quarrelCenter);
	xfer->xferObjectID(&m_quarrelPartner);
	m_appliedConditions.xfer(xfer);
}

void EmotionTrackerUpdate::xferPromotionEmotions(Xfer* xfer)
{
	xfer->xferUnsignedInt(&m_promotionEmotions);
}

void EmotionTrackerUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xferEmotionState(xfer);
	xferRetailBlocks(xfer, TRUE);
}

void EmotionTrackerUpdate::xfer(Xfer* xfer)
{
	const XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	xferEmotionState(xfer);
	xferRetailBlocks(xfer, version >= 2);
}

void EmotionTrackerUpdate::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection<Xfer>(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{"forced-emotion", [this](Xfer* x) {
			x->xferInt(&m_pendingForcedType);
			x->xferBool(&m_forced);
		}, [this] {
			m_pendingForcedType = -1;
			m_forced = FALSE;
		}},
		{"scripted-fear", [this](Xfer* x) {
			for (ObjectID& source : m_pendingScriptedFear)
				x->xferObjectID(&source);
			x->xferUnsignedInt(&m_scriptedFearLockUntil);
		}, [this] {
			m_pendingScriptedFear.fill(INVALID_ID);
			m_scriptedFearLockUntil = 0;
		}}
	});
}

void EmotionTrackerUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	if (m_activeEntry >= 0 && m_activeEntry < static_cast<Int>(getEmotionTrackerUpdateModuleData()->m_emotions.size()))
		getObject()->setModelConditionFlags(m_appliedConditions);
	else
	{
		m_activeEntry = -1;
		m_scriptedFearLockUntil = 0;
	}
}

void LargeGroupBonusUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] = {
		{ "UpdateRate", INI::parseDurationUnsignedInt, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_updateRate) },
		{ "HordeMemberFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_memberFilter) },
		{ "Count", INI::parseInt, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_count) },
		{ "Radius", INI::parseReal, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_radius) },
		{ "RubOffRadius", INI::parseReal, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_rubOffRadius) },
		{ "AlliesOnly", INI::parseBool, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_alliesOnly) },
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(LargeGroupBonusUpdateModuleData, m_modifier) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

LargeGroupBonusUpdate::~LargeGroupBonusUpdate() = default;

Int LargeGroupBonusUpdate::countMembers(const Object* group) const
{
	const auto* horde = HordeContain::get(group);
	if (!horde)
		return 0;
	const auto& filter = getLargeGroupBonusUpdateModuleData()->m_memberFilter;
	const auto& members = *horde->getContainedItemsList();
	return static_cast<Int>(std::count_if(members.begin(), members.end(), [&](const Object* member)
	{
		return !member->isEffectivelyDead() && !member->isDestroyed() && filter.matchesObject(getObject(), member);
	}));
}

LargeGroupBonusRules::Neighbour LargeGroupBonusUpdate::describeNeighbour(const Object* target, Int members) const
{
	const auto* data = getLargeGroupBonusUpdateModuleData();
	LargeGroupBonusRules::Neighbour neighbour;
	for (BehaviorModule** module = target->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() != getModuleNameKey())
			continue;
		const auto* bonus = static_cast<const LargeGroupBonusUpdate*>(*module);
		const Bool same = bonus->getLargeGroupBonusUpdateModuleData()->m_modifier == data->m_modifier;
		neighbour.carriesSameBonus = neighbour.carriesSameBonus || same;
		neighbour.reachedSameBonus = neighbour.reachedSameBonus || (same && bonus->m_meetsThreshold);
		neighbour.reachedAnyBonus = neighbour.reachedAnyBonus || bonus->m_meetsThreshold;
	}
	neighbour.hasCountedMembers = members > 0 || (neighbour.reachedAnyBonus && !HordeContain::get(target) &&
		data->m_memberFilter.matchesObject(getObject(), target));
	return neighbour;
}

UpdateSleepTime LargeGroupBonusUpdate::update()
{
	Object* self = getObject();
	const auto* data = getLargeGroupBonusUpdateModuleData();
	if (self->isEffectivelyDead() || self->isDestroyed() ||
		data->m_count <= 0 || AttributeModifiers::findList(data->m_modifier) < 0)
		return UPDATE_SLEEP_FOREVER;

	Int count = 1 + countMembers(self);
	Bool rubOff = FALSE;
	const Real scanRadius = std::max(data->m_radius, data->m_rubOffRadius);
	if (scanRadius > 0.0f && count < data->m_count)
	{
		const Real walkBeyond = self->getGeometryInfo().getBoundingCircleRadius() + TheGlobalData->m_partitionCellSize;
		SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self, scanRadius, FROM_BOUNDINGSPHERE_2D,
			nullptr, ITER_FASTEST, nullptr, walkBeyond);
		MemoryPoolObjectHolder holder(iter);
		for (Object* target = iter->first(); target && count < data->m_count; target = iter->next())
		{
			if (target->isEffectivelyDead() || target->isDestroyed() ||
				(data->m_alliesOnly && self->getRelationship(target) != ALLIES))
				continue;

			const Real distance = WWMath::SqrtfOrigin(ThePartitionManager->getDistanceSquared(self, target, FROM_CENTER_2D));
			const Int members = countMembers(target);
			if (LargeGroupBonusRules::countsHorde(distance, target->getGeometryInfo().getBoundingCircleRadius(), data->m_radius))
				count += members;
			rubOff = rubOff || LargeGroupBonusRules::rubsOff(distance, data->m_rubOffRadius, describeNeighbour(target, members));
		}
	}

	m_meetsThreshold = count >= data->m_count;
	const auto owner = AttributeModifiers::ownerOf(self, getModuleTagNameKey());
	if (m_meetsThreshold || rubOff)
		AttributeModifiers::apply(self, data->m_modifier, 0, 0, owner);
	else
		AttributeModifiers::remove(self, data->m_modifier, owner);
	return UPDATE_SLEEP(std::max(data->m_updateRate, 1u));
}

void LargeGroupBonusUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferBool(&m_meetsThreshold);
}

void LargeGroupBonusUpdate::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	xfer->xferBool(&m_meetsThreshold);
}

void LargeGroupBonusUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void AttributeModifierAuraUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const char* const abilityConditions[] = { "MOUNTED", "WEAPON_TOGGLE", nullptr };
	static const FieldParse fields[] =
	{
		{ "StartsActive", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_startsActive) },
		{ "BonusName", INI::parseAsciiString, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_bonusName) },
		{ "RefreshDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_refreshDelay) },
		{ "Range", INI::parseReal, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_range) },
		{ "ObjectFilter", parseAuraFilter, nullptr, 0 },
		{ "TargetEnemy", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_targetEnemy) },
		{ "AllowPowerWhenAttacking", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_allowPowerWhenAttacking) },
		{ "RequiredConditions", INI::parseBitString32, abilityConditions, offsetof(AttributeModifierAuraUpdateModuleData, m_requiredConditions) },
		{ "AntiCategory", parseCategoryMask, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_antiCategories) },
		{ "AntiFX", INI::parseAsciiString, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_antiFX) },
		{ "AffectGood", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_affectGood) },
		{ "AffectEvil", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_affectEvil) },
		{ "RunWhileDead", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_runWhileDead) },
		{ "AllowSelf", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_allowSelf) },
		{ "AffectContainedOnly", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_affectContainedOnly) },
		{ "MaxActiveRank", INI::parseInt, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_maxActiveRank) },
		{ "RequiresAllConflictingTriggers", INI::parseBool, nullptr, offsetof(AttributeModifierAuraUpdateModuleData, m_requiresAllConflictingTriggers) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
	p.add(UpgradeMuxData::getFieldParse(), offsetof(AttributeModifierAuraUpdateModuleData, m_upgradeMuxData));
}

AttributeModifierAuraUpdate::AttributeModifierAuraUpdate( Thing *thing, const ModuleData *moduleData ) :
	UpdateModule( thing, moduleData ),
	m_targetsLastPulse( 0 )
{
	setWakeFrame(getObject(), getAttributeModifierAuraUpdateModuleData()->m_startsActive ? UPDATE_SLEEP_NONE : UPDATE_SLEEP_FOREVER);
}

AttributeModifierAuraUpdate::~AttributeModifierAuraUpdate()
{
}

void AttributeModifierAuraUpdate::onObjectCreated()
{
	if (getAttributeModifierAuraUpdateModuleData()->m_startsActive)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

Bool AttributeModifierAuraUpdate::isAuraActive() const
{
	return getAttributeModifierAuraUpdateModuleData()->m_startsActive || isAlreadyUpgraded();
}

void RadiateFearUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "InitiallyActive", INI::parseBool, nullptr, offsetof(RadiateFearUpdateModuleData, m_initiallyActive) },
		{ "GenerateFear", INI::parseBool, nullptr, offsetof(RadiateFearUpdateModuleData, m_generateFear) },
		{ "GenerateTerror", INI::parseBool, nullptr, offsetof(RadiateFearUpdateModuleData, m_generateTerror) },
		{ "GenerateUncontrollableFear", INI::parseBool, nullptr, offsetof(RadiateFearUpdateModuleData, m_generateUncontrollableFear) },
		{ "WhichSpecialPower", INI::parseInt, nullptr, offsetof(RadiateFearUpdateModuleData, m_whichSpecialPower) },
		{ "EmotionPulseRadius", INI::parseReal, nullptr, offsetof(RadiateFearUpdateModuleData, m_pulseRadius) },
		{ "EmotionPulseInterval", INI::parseDurationUnsignedInt, nullptr, offsetof(RadiateFearUpdateModuleData, m_pulseInterval) },
		{ "VictimFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(RadiateFearUpdateModuleData, m_victimFilter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
	p.add(UpgradeMuxData::getFieldParse(), offsetof(RadiateFearUpdateModuleData, m_upgrades));
}

UpdateSleepTime RadiateFearUpdate::update()
{
	const auto* data = getRadiateFearUpdateModuleData();
	Object* self = getObject();
	if (self->isEffectivelyDead() || data->m_pulseRadius <= 0.0f ||
		!(data->m_generateFear || data->m_generateTerror || data->m_generateUncontrollableFear))
		return UPDATE_SLEEP_FOREVER;

	UpgradeMaskType activation, conflicting;
	data->m_upgrades.getUpgradeActivationMasks(activation, conflicting);
	UpgradeMaskType upgrades = self->getObjectCompletedUpgradeMask();
	if (const Player* player = self->getControllingPlayer())
		upgrades.set(player->getCompletedUpgradeMask());
	const Bool activated = activation.any() && (data->m_upgrades.m_requiresAllTriggers ?
		upgrades.testForAll(activation) : upgrades.testForAny(activation));
	if ((!data->m_initiallyActive && !activated) || upgrades.testForAny(conflicting) || self->isDisabled())
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);

	const UnsignedInt interval = data->m_pulseInterval ? data->m_pulseInterval : LOGICFRAMES_PER_SECOND;
	if (auto* lua = LuaScriptEngine::active();
		lua && lua->dispatch(*self, "BeScary", {}, data->m_pulseRadius))
		return UPDATE_SLEEP(interval + self->getID() % 5);
	SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), data->m_pulseRadius, FROM_CENTER_2D);
	MemoryPoolObjectHolder holder(iter);
	std::vector<Object*> targets;
	for (Object* victim = iter->first(); victim; victim = iter->next())
	{
		if (self->getRelationship(victim) != ENEMIES || !data->m_victimFilter.matchesObject(self, victim))
			continue;
		if (Object* anchor = HordeContain::getAnchor(victim))
			victim = anchor;
		targets.push_back(victim);
	}
	std::sort(targets.begin(), targets.end(), [](const Object* a, const Object* b) { return a->getID() < b->getID(); });
	targets.erase(std::unique(targets.begin(), targets.end()), targets.end());
	const EmotionType emotion = data->m_generateTerror ? EMOTION_TERROR :
		(data->m_generateUncontrollableFear ? EMOTION_UNCONTROLLABLE_FEAR : EMOTION_FEAR);
	for (Object* victim : targets)
	{
		if (EmotionTrackerUpdate::signal(victim, emotion, self, TRUE) && RetailTestCommands::tracesCombat())
		{
			const auto* ai = victim->getAI();
			const UnsignedInt now = TheGameLogic->getFrame();
			const UnsignedInt remaining = ai && ai->getRetailFearDeadline() > now ? ai->getRetailFearDeadline() - now : 0;
			std::fprintf(stderr, "TEST fear frame=%u source=%u(%s) victim=%u(%s) duration=%u terror=%d\n",
				now, unsigned(self->getID()), self->getTemplate()->getName().str(),
				unsigned(victim->getID()), victim->getTemplate()->getName().str(),
				remaining, data->m_generateTerror);
			std::fflush(stderr);
		}
	}
	return UPDATE_SLEEP(interval + self->getID() % 5);
}

RadiateFearUpdate::~RadiateFearUpdate() = default;

void RadiateFearUpdate::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
}

void RadiateFearUpdate::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
}

void RadiateFearUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

Bool AttributeModifierAuraUpdate::resetUpgrade( const UpgradeMaskType& keyMask )
{
	const Bool reset = UpgradeMux::resetUpgrade(keyMask);
	if (reset && !getAttributeModifierAuraUpdateModuleData()->m_upgradeMuxData.m_permanent)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
	return reset;
}

void AttributeModifierAuraUpdate::pulse()
{
	const AttributeModifierAuraUpdateModuleData* data = getAttributeModifierAuraUpdateModuleData();
	Object* self = getObject();
	m_targetsLastPulse = 0;
	const Int list = AttributeModifiers::findList(data->m_bonusName);
	if (list < 0)
		return;
	if ((data->m_requiredConditions & AbilityRules::ABILITY_CONDITION_MOUNTED) && !self->testWeaponSetFlag(WEAPONSET_MOUNTED))
		return;
	const UnsignedInt duration = pulseDuration(list, data->m_refreshDelay);
	const SpecialPowerObjectFilter* filter = data->m_hasObjectFilter ? &data->m_objectFilter : nullptr;
	const Bool alignmentFilter = data->m_affectGood || data->m_affectEvil;
	const AttributeModifiers::Sides sides = alignmentFilter ? AttributeModifiers::SIDES_ALL
		: data->m_targetEnemy ? AttributeModifiers::SIDES_ENEMIES : AttributeModifiers::SIDES_ALLIES;
	const FXList* antiFX = data->m_antiCategories && data->m_antiFX.isNotEmpty() && TheFXListStore ?
		TheFXListStore->findFXList(data->m_antiFX.str()) : nullptr;
	const auto affect = [&](Object* target)
	{
		if (target->isEffectivelyDead())
			return;
		if (target == self && !data->m_allowSelf)
			return;
		if (filter && !objectFilterMatches(*filter, self, target))
			return;
		if (target != self && !AttributeModifiers::sidesMatch(self, target, filter, sides))
			return;
		if (alignmentFilter && !AttributeModifierRules::alignmentAllowed(data->m_affectGood, data->m_affectEvil, isEvil(target)))
			return;
		if (!AttributeModifierRules::rankAllowed(data->m_maxActiveRank, rankOf(target)))
			return;
		if (AttributeModifiers::apply(target, list, duration, data->m_antiCategories))
		{
			FeatureFence::note(FeatureFence::FenceEvent::Aura, self->getID(), target->getID(), nullptr);
			++m_targetsLastPulse;
			if (antiFX)
				TheGameLogic->playFXObj(antiFX, target);
		}
	};

	if (data->m_affectContainedOnly)
	{
		ContainModuleInterface* contain = self->getContain();
		const ContainedItemsList* items = contain ? contain->getContainedItemsList() : nullptr;
		if (items)
		{
			for (Object* target : *items)
				affect(target);
		}
		return;
	}
	if (data->m_allowSelf)
		affect(self);
	if (data->m_range <= 0.0f)
		return;
	SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self, data->m_range + AuraRange::kSearchMargin, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object* target = iter->first(); target; target = iter->next())
	{
		if (target != self && AuraRange::reaches(data->m_range, squaredDistance(self, target)))
			affect(target);
	}
}

UpdateSleepTime AttributeModifierAuraUpdate::update()
{
	const AttributeModifierAuraUpdateModuleData* data = getAttributeModifierAuraUpdateModuleData();
	Object* self = getObject();
	if (!isAuraActive())
		return UPDATE_SLEEP_FOREVER;
	if (self->isEffectivelyDead() && !data->m_runWhileDead)
		return UPDATE_SLEEP_FOREVER;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || self->testStatus(OBJECT_STATUS_SOLD))
		return UPDATE_SLEEP(LOGICFRAMES_PER_SECOND);
	pulse();
	if (traces() && m_targetsLastPulse > 0)
		std::fprintf(stderr, "TEST aura frame=%u owner=%u(%s) bonus=%s targets=%d\n", TheGameLogic->getFrame(),
			static_cast<unsigned>(self->getID()), self->getTemplate()->getName().str(), data->m_bonusName.str(), m_targetsLastPulse);
	return UPDATE_SLEEP(data->m_refreshDelay > 0 ? data->m_refreshDelay : LOGICFRAMES_PER_SECOND);
}

void AttributeModifierAuraUpdate::crc( Xfer *xfer )
{
	UpdateModule::crc(xfer);
	upgradeMuxCRC(xfer);
}

void AttributeModifierAuraUpdate::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
	upgradeMuxXfer(xfer);
	xfer->xferInt(&m_targetsLastPulse);
}

void AttributeModifierAuraUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
	upgradeMuxLoadPostProcess();
}

void PassiveAreaEffectBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "EffectRadius", INI::parseReal, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_effectRadius) },
		{ "PingDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_pingDelay) },
		{ "HealPercentPerSecond", INI::parsePercentToReal, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_healPercentPerSecond) },
		{ "ModifierName", parseNameAppend, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_modifierNames) },
		{ "AllowFilter", parseAllowFilter, nullptr, 0 },
		{ "UpgradeRequired", INI::parseAsciiString, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_upgradeRequired) },
		{ "NonStackable", INI::parseBool, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_nonStackable) },
		{ "AntiCategories", parseCategoryMask, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_antiCategories) },
		{ "AntiFX", INI::parseAsciiString, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_antiFX) },
		{ "HealFX", INI::parseAsciiString, nullptr, offsetof(PassiveAreaEffectBehaviorModuleData, m_healFX) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

PassiveAreaEffectBehavior::PassiveAreaEffectBehavior( Thing *thing, const ModuleData *moduleData ) :
	UpdateModule( thing, moduleData )
{
	setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
}

PassiveAreaEffectBehavior::~PassiveAreaEffectBehavior()
{
}

UpdateSleepTime PassiveAreaEffectBehavior::update()
{
	const PassiveAreaEffectBehaviorModuleData* data = getPassiveAreaEffectBehaviorModuleData();
	Object* self = getObject();
	const UnsignedInt delay = data->m_pingDelay > 0 ? data->m_pingDelay : LOGICFRAMES_PER_SECOND;
	if (self->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (self->testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION))
		return UPDATE_SLEEP(delay);
	if (data->m_upgradeRequired.isNotEmpty() && !hasUpgradeNamed(self, data->m_upgradeRequired))
		return UPDATE_SLEEP(delay);

	std::vector<Int> lists;
	for (const AsciiString& name : data->m_modifierNames)
	{
		const Int list = AttributeModifiers::findList(name);
		if (list >= 0)
			lists.push_back(list);
	}
	const Real healFraction = data->m_healPercentPerSecond * INT_TO_REAL(delay) / INT_TO_REAL(LOGICFRAMES_PER_SECOND);
	const FXList* healFX = data->m_healFX.isNotEmpty() && TheFXListStore ? TheFXListStore->findFXList(data->m_healFX.str()) : nullptr;
	const SpecialPowerObjectFilter* filter = data->m_hasAllowFilter ? &data->m_allowFilter : nullptr;
	Int affected = 0;

	SimpleObjectIterator* iter = ThePartitionManager->iterateObjectsInRange(self, data->m_effectRadius + AuraRange::kSearchMargin, FROM_CENTER_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object* target = iter->first(); target; target = iter->next())
	{
		if (!AuraRange::reaches(data->m_effectRadius, squaredDistance(self, target)))
			continue;
		if (target->isEffectivelyDead())
			continue;
		if (filter && !objectFilterMatches(*filter, self, target))
			continue;
		if (!AttributeModifiers::sidesMatch(self, target, filter, AttributeModifiers::SIDES_ALLIES))
			continue;
		for (Int list : lists)
			AttributeModifiers::apply(target, list, pulseDuration(list, delay), data->m_antiCategories);
		BodyModuleInterface* body = target->getBodyModule();
		if (healFraction > 0.0f && body && body->getHealth() < body->getMaxHealth() && !(data->m_nonStackable && healedRecently(body, delay)))
		{
			DamageInfo heal;
			heal.in.m_damageType = DAMAGE_HEALING;
			heal.in.m_deathType = DEATH_NONE;
			heal.in.m_sourceID = self->getID();
			heal.in.m_amount = body->getMaxHealth() * healFraction;
			body->attemptHealing(&heal);
			if (healFX)
				TheGameLogic->playFXObj(healFX, target);
		}
		++affected;
	}
	if (traces() && affected > 0 && !lists.empty())
		std::fprintf(stderr, "TEST passive frame=%u owner=%u(%s) lists=%d targets=%d\n", TheGameLogic->getFrame(),
			static_cast<unsigned>(self->getID()), self->getTemplate()->getName().str(), static_cast<int>(lists.size()), affected);
	return UPDATE_SLEEP(delay);
}

void PassiveAreaEffectBehavior::crc( Xfer *xfer )
{
	UpdateModule::crc(xfer);
}

void PassiveAreaEffectBehavior::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpdateModule::xfer(xfer);
}

void PassiveAreaEffectBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

void AttributeModifierUpgradeModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpgradeModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "AttributeModifier", INI::parseAsciiString, nullptr, offsetof(AttributeModifierUpgradeModuleData, m_attributeModifier) },
		{ "CustomAnimAndDuration", SpecialPowerAnimation::parse, nullptr, offsetof(AttributeModifierUpgradeModuleData, m_customAnimAndDuration) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

AttributeModifierUpgrade::AttributeModifierUpgrade( Thing *thing, const ModuleData *moduleData ) :
	UpgradeModule( thing, moduleData )
{
}

AttributeModifierUpgrade::~AttributeModifierUpgrade()
{
}

void AttributeModifierUpgrade::upgradeImplementation()
{
	const AttributeModifierUpgradeModuleData* data = getAttributeModifierUpgradeModuleData();
	Object* self = getObject();
	const Bool applied = AttributeModifiers::apply(self, data->m_attributeModifier, AttributeModifierHelper::USE_LIST_DURATION, 0, AttributeModifiers::ownerOf(getObject(), getModuleTagNameKey()));
	if (traces())
		std::fprintf(stderr, "TEST modifier upgrade frame=%u object=%u(%s) list=%s applied=%d\n", TheGameLogic->getFrame(),
			static_cast<unsigned>(self->getID()), self->getTemplate()->getName().str(), data->m_attributeModifier.str(), applied ? 1 : 0);
}

Bool AttributeModifierUpgrade::resetUpgrade( const UpgradeMaskType& keyMask )
{
	const Bool reset = UpgradeMux::resetUpgrade(keyMask);
	if (reset)
		AttributeModifiers::remove(getObject(), getAttributeModifierUpgradeModuleData()->m_attributeModifier, AttributeModifiers::ownerOf(getObject(), getModuleTagNameKey()));
	return reset;
}

void AttributeModifierUpgrade::crc( Xfer *xfer )
{
	UpgradeModule::crc(xfer);
}

void AttributeModifierUpgrade::xfer( Xfer *xfer )
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	UpgradeModule::xfer(xfer);
}

void AttributeModifierUpgrade::loadPostProcess()
{
	UpgradeModule::loadPostProcess();
}

namespace RotwkModifierModules
{
void applyHordeFormationModifiers( Object* horde )
{
	if (!horde || !horde->getAttributeModifierHelper())
		return;
	const HordeContain* contain = HordeContain::get(horde);
	if (!contain)
		return;
	for (const AsciiString& name : contain->getFormationModifiers())
		AttributeModifiers::apply(horde, name, 0, 0, AttributeModifiers::ownerOf(horde, contain->getModuleTagNameKey()));
}
}

namespace RotwkModifierModules
{
void removeHordeFormationModifiers( Object* horde )
{
	if (!horde || !horde->getAttributeModifierHelper())
		return;
	const HordeContain* contain = HordeContain::get(horde);
	if (!contain)
		return;
	for (const AsciiString& name : contain->getFormationModifiers())
		AttributeModifiers::remove(horde, name, AttributeModifiers::ownerOf(horde, contain->getModuleTagNameKey()));
}
}

AllowBannerSpawnUpgrade::~AllowBannerSpawnUpgrade() = default;
void AllowBannerSpawnUpgrade::crc(Xfer* xfer) { UpgradeModule::crc(xfer); }
void AllowBannerSpawnUpgrade::xfer(Xfer* xfer) { UpgradeModule::xfer(xfer); }
void AllowBannerSpawnUpgrade::loadPostProcess() { UpgradeModule::loadPostProcess(); }

void AllowBannerSpawnUpgrade::upgradeImplementation()
{
	setUpgradeExecuted(TRUE);
	const auto* building = getObject()->getContain();
	if (!building)
		return;
	const auto* occupants = building->getContainedItemsList();
	if (!occupants)
		return;
	for (Object* occupant : *occupants)
		if (auto* horde = const_cast<HordeContain*>(HordeContain::get(occupant)))
			horde->onRankAdvanced(occupant->getExperienceTracker()->getRank());
}

namespace
{
using RetailRegistryDump::DecodedField;
using RetailRegistryDump::parserAddress;
using RetailRegistryDump::stored;

std::string dumpedCategories(UnsignedInt mask)
{
	std::vector<std::string> names;
	const char* const* categories = AttributeModifierRules::categoryNames();
	for (Int category = 0; categories[category]; ++category)
		if (mask & AttributeModifierRules::categoryBit(category))
			names.push_back(categories[category]);
	return RetailRegistryDump::listText(names, ' ');
}

const RetailRegistryDump::Registration kDumpCategoryMask(parserAddress(parseCategoryMask), "bitflags:ModifierCategory",
	[](const unsigned char* field, const void*, const unsigned char*) { return DecodedField{ dumpedCategories(stored<UnsignedInt>(field)) }; });
const RetailRegistryDump::Registration kDumpAuraFilter(parserAddress(parseAuraFilter), "inline_struct:object_filter",
	[](const unsigned char*, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(SpecialPowerObjectFilter::parse), reinterpret_cast<const unsigned char*>(&reinterpret_cast<const AttributeModifierAuraUpdateModuleData*>(object)->m_objectFilter), userData, object); });
const RetailRegistryDump::Registration kDumpAllowFilter(parserAddress(parseAllowFilter), "inline_struct:object_filter",
	[](const unsigned char*, const void* userData, const unsigned char* object) { return RetailRegistryDump::decodeWith(parserAddress(SpecialPowerObjectFilter::parse), reinterpret_cast<const unsigned char*>(&reinterpret_cast<const PassiveAreaEffectBehaviorModuleData*>(object)->m_allowFilter), userData, object); });
const RetailRegistryDump::Registration kDumpNameAppend(parserAddress(parseNameAppend), "list_of:astr",
	[](const unsigned char* field, const void*, const unsigned char*) { return DecodedField{ RetailRegistryDump::joinedText(stored<std::vector<AsciiString>>(field), [](const AsciiString& name) { return std::string(name.str()); }) }; });
}
