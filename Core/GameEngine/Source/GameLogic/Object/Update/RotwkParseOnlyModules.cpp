#include "PreRTS.h"

#include "GameLogic/Module/RotwkParseOnlyModules.h"

#include "Common/AttributeModifierRules.h"
#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/RetailFileLayers.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/HordeAIUpdate.h"
#include "GameLogic/Object.h"
#if !RTS_GENERALS
#include "Common/Player.h"
#include "Common/RandomValue.h"
#include "Common/RetailFileLayers.h"
#include "Common/RotwkDuration.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/AttributeModifierHelper.h"
#include "GameLogic/Module/CrateCollide.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RotwkModifierModules.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RetailTestCommands.h"
#endif

void StancesBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "StanceTemplate", INI::parseAsciiString, nullptr, offsetof(StancesBehaviorModuleData, m_stanceTemplate) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

void LargeGroupAudioUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "Key", INI::parseAsciiStringVectorAppend, nullptr, offsetof(LargeGroupAudioUpdateModuleData, m_keys) },
		{ "UnitWeight", INI::parseUnsignedShort, nullptr, offsetof(LargeGroupAudioUpdateModuleData, m_unitWeight) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

void PickupStuffUpdateModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "SkirmishAIOnly", INI::parseBool, nullptr, offsetof(PickupStuffUpdateModuleData, m_skirmishAIOnly) },
		{ "StuffToPickUp", SpecialPowerObjectFilter::parse, nullptr, offsetof(PickupStuffUpdateModuleData, m_stuffToPickUp) },
		{ "ScanRange", INI::parseReal, nullptr, offsetof(PickupStuffUpdateModuleData, m_scanRange) },
		{ "ScanIntervalSeconds", INI::parseReal, nullptr, offsetof(PickupStuffUpdateModuleData, m_scanIntervalSeconds) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

void HitReactionBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "HitReactionLifeTimer1", INI::parseDurationUnsignedInt, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionLifeTimer1) },
		{ "HitReactionLifeTimer2", INI::parseDurationUnsignedInt, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionLifeTimer2) },
		{ "HitReactionLifeTimer3", INI::parseDurationUnsignedInt, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionLifeTimer3) },
		{ "HitReactionThreshold1", INI::parseReal, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionThreshold1) },
		{ "HitReactionThreshold2", INI::parseReal, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionThreshold2) },
		{ "HitReactionThreshold3", INI::parseReal, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitReactionThreshold3) },
		{ "FastHitsResetReaction", INI::parseBool, nullptr, offsetof(HitReactionBehaviorModuleData, m_fastHitsResetReaction) },
		{ "HitsParalyze", INI::parseBool, nullptr, offsetof(HitReactionBehaviorModuleData, m_hitsParalyze) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

void CastleMemberBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	BehaviorModuleData::buildFieldParse(p);
	static const FieldParse fields[] =
	{
		{ "CountsForEvaCastleBreached", INI::parseBool, nullptr, offsetof(CastleMemberBehaviorModuleData, m_countsForEvaCastleBreached) },
		{ "StoreUpgradePrice", INI::parseBool, nullptr, offsetof(CastleMemberBehaviorModuleData, m_storeUpgradePrice) },
		{ "BeingBuiltSound", INI::parseAsciiString, nullptr, offsetof(CastleMemberBehaviorModuleData, m_beingBuiltSound) },
		{ "CampDestroyedAllyEvaEvent", INI::parseAsciiString, nullptr, offsetof(CastleMemberBehaviorModuleData, m_campDestroyedAllyEvaEvent) },
		{ "CampDestroyedAttackerEvaEvent", INI::parseAsciiString, nullptr, offsetof(CastleMemberBehaviorModuleData, m_campDestroyedAttackerEvaEvent) },
		{ "CampDestroyedOwnerEvaEvent", INI::parseAsciiString, nullptr, offsetof(CastleMemberBehaviorModuleData, m_campDestroyedOwnerEvaEvent) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

#define DEFINE_PARSE_ONLY_SNAPSHOT(Module, Base) \
	Module::~Module() = default; \
	void Module::crc(Xfer* xfer) { Base::crc(xfer); } \
	void Module::xfer(Xfer* xfer) { Base::xfer(xfer); } \
	void Module::loadPostProcess() { Base::loadPostProcess(); }

DEFINE_PARSE_ONLY_SNAPSHOT(LargeGroupAudioUpdate, UpdateModule)
DEFINE_PARSE_ONLY_SNAPSHOT(HordeMemberCollide, BehaviorModule)

PickupStuffUpdate::~PickupStuffUpdate() = default;

void PickupStuffUpdate::crc(Xfer* xfer) { UpdateModule::crc(xfer); }
void PickupStuffUpdate::xfer(Xfer* xfer) { UpdateModule::xfer(xfer); }

void PickupStuffUpdate::loadPostProcess()
{
	UpdateModule::loadPostProcess();
#if !RTS_GENERALS
	if (RetailFileLayers::enabled() && getObject()->getAIUpdateInterface() &&
		getPickupStuffUpdateModuleData()->m_scanRange > 0.0f && friend_getNextCallFrame() == UPDATE_SLEEP_FOREVER)
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
#endif
}

void PickupStuffUpdate::crcRetailState(Xfer* xfer)
{
	UnsignedInt wakeFrame = friend_getNextCallFrame();
	xfer->xferUnsignedInt(&wakeFrame);
}

UpdateSleepTime PickupStuffUpdate::update()
{
#if !RTS_GENERALS
	Object* self = getObject();
	auto* ai = self->getAIUpdateInterface();
	const auto* data = getPickupStuffUpdateModuleData();
	if (!RetailFileLayers::enabled() || !ai || data->m_scanRange <= 0.0f)
		return UPDATE_SLEEP_FOREVER;

	const auto interval = UPDATE_SLEEP(static_cast<UnsignedInt>(MAX(1.0f,
		data->m_scanIntervalSeconds * LOGICFRAMES_PER_SECOND)));
	if ((data->m_skirmishAIOnly && !self->getControllingPlayer()->isSkirmishAIPlayer()) ||
		self->isEffectivelyDead() || self->getEnclosingContainedBy() || !ai->isIdle())
		return interval;

	auto* iter = ThePartitionManager->iterateObjectsInRange(self->getPosition(), data->m_scanRange, FROM_CENTER_2D);
	MemoryPoolObjectHolder holder(iter);
	Object* nearest = nullptr;
	Real nearestDistance = sqr(data->m_scanRange);
	for (Object* candidate = iter->first(); candidate; candidate = iter->next())
	{
		if (candidate == self || candidate->isEffectivelyDead() ||
			!data->m_stuffToPickUp.matchesObject(self, candidate))
			continue;
		const Real distance = ThePartitionManager->getDistanceSquared(self, candidate, FROM_CENTER_2D);
		if (distance > nearestDistance || (nearest && distance == nearestDistance && candidate->getID() >= nearest->getID()))
			continue;
		for (auto** module = candidate->getBehaviorModules(); *module; ++module)
		{
			auto* crate = dynamic_cast<CrateCollide*>(*module);
			if (crate && crate->wouldLikeToCollideWith(self))
			{
				nearest = candidate;
				nearestDistance = distance;
				break;
			}
		}
	}
	if (nearest)
		ai->aiMoveToObject(nearest, CMD_FROM_AI);
	return interval;
#else
	return UPDATE_SLEEP_FOREVER;
#endif
}

void HordeMemberCollide::onCollide(Object* other, const Coord3D*, const Coord3D*)
{
	HordeAIUpdate::memberCollided(getObject(), other);
}
CastleMemberBehavior::~CastleMemberBehavior()
{
	stopBeingBuiltSound();
}

void CastleMemberBehavior::onDelete()
{
	stopBeingBuiltSound();
	BehaviorModule::onDelete();
}

void CastleMemberBehavior::stopBeingBuiltSound()
{
	if (m_beingBuiltHandle == 0)
		return;
	if (TheAudio)
		TheAudio->removeAudioEvent(m_beingBuiltHandle);
	m_beingBuiltHandle = 0;
}

void CastleMemberBehavior::onModelConditionChanged(const ModelConditionFlags& previous, const ModelConditionFlags& current)
{
	const Bool wasBuilding = previous.test(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
	const Bool isBuilding = current.test(MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED);
	if (!isBuilding)
	{
		if (wasBuilding)
			stopBeingBuiltSound();
		return;
	}
	const AsciiString& soundName = getCastleMemberBehaviorModuleData()->m_beingBuiltSound;
	if (soundName.isEmpty() || soundName.compareNoCase("None") == 0 || !TheAudio)
		return;
	if (m_beingBuiltHandle != 0 && TheAudio->isCurrentlyPlaying(m_beingBuiltHandle))
		return;
	AudioEventRTS sound(soundName);
	sound.setObjectID(getObject()->getID());
	m_beingBuiltHandle = TheAudio->addAudioEvent(&sound);
}

CastleMemberBehavior* CastleMemberBehavior::find(const Object* object)
{
	if (!object || !RetailFileLayers::enabled() || !object->areModulesReady())
		return nullptr;
	static const NameKeyType key = NAMEKEY("CastleMemberBehavior");
	for (BehaviorModule** module = object->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() == key)
			return static_cast<CastleMemberBehavior*>(*module);
	}
	return nullptr;
}

void CastleMemberBehavior::linkToCastle(Object& object, ObjectID castleID, ObjectID keepID, Bool isKeep, Bool ownedByCastle)
{
	if (CastleMemberBehavior* member = find(&object))
	{
		member->m_castleID = castleID;
		member->m_keepID = keepID;
		member->m_isKeep = isKeep;
		member->m_ownedByCastle = ownedByCastle;
	}
}

void CastleMemberBehavior::recordUpgradePrice(Object& object, UnsignedInt cost)
{
	CastleMemberBehavior* member = find(&object);
	if (!member || !member->getCastleMemberBehaviorModuleData()->m_storeUpgradePrice || cost == 0)
		return;
	member->m_storedUpgradePrice += cost;
	const Int basePaid = object.getConstructionCostPaid();
	const UnsignedInt base = basePaid >= 0 ? static_cast<UnsignedInt>(basePaid) : 0u;
	object.setConstructionCostPaid(base + cost);
}

void CastleMemberBehavior::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present,
	{
		{ "castle-member", [this](Xfer* x)
		{
			x->xferObjectID(&m_castleID);
			x->xferObjectID(&m_keepID);
			x->xferBool(&m_isKeep);
			x->xferBool(&m_ownedByCastle);
			x->xferUnsignedInt(&m_storedUpgradePrice);
		}, [this]
		{
			m_castleID = INVALID_ID;
			m_keepID = INVALID_ID;
			m_isKeep = FALSE;
			m_ownedByCastle = FALSE;
			m_storedUpgradePrice = 0;
		} }
	});
}

void CastleMemberBehavior::crc(Xfer* xfer)
{
	BehaviorModule::crc(xfer);
	if (RetailFileLayers::enabled())
		xferRetailBlocks(xfer, TRUE);
}

void CastleMemberBehavior::xfer(Xfer* xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	BehaviorModule::xfer(xfer);
	if (RetailFileLayers::enabled())
		xferRetailBlocks(xfer, version >= 2);
}

void CastleMemberBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
#if !RTS_GENERALS
DEFINE_PARSE_ONLY_SNAPSHOT(HordeNotifyTargetsOfImminentProbableCrushingUpdate, UpdateModule)
DEFINE_PARSE_ONLY_SNAPSHOT(NotifyTargetsOfImminentProbableCrushingUpdate, UpdateModule)
#endif

#undef DEFINE_PARSE_ONLY_SNAPSHOT

HitReactionBehavior::~HitReactionBehavior() = default;

UpdateSleepTime HitReactionBehavior::update()
{
	Object* object = getObject();
	const auto* body = object->getBodyModule();
	if (!body)
		return UPDATE_SLEEP_FOREVER;

	const Real health = body->getHealth();
	const Real damage = m_previousHealth - health;
	m_previousHealth = health;
	const auto* data = getHitReactionBehaviorModuleData();
	const Bool dead = object->isEffectivelyDead() || health <= 0.0f;
	const Bool wasReacting = m_remaining != 0;
	if (m_remaining && (--m_remaining == 0 || dead))
	{
		object->clearModelConditionState(MODELCONDITION_HIT_REACTION);
		object->clearModelConditionState(static_cast<ModelConditionFlagType>(m_level));
		m_remaining = 0;
	}
	if (dead)
		return UPDATE_SLEEP_FOREVER;
	if (!(damage > 0.0f) || (m_remaining && !data->m_fastHitsResetReaction))
		return UPDATE_SLEEP_NONE;

	const Real thresholds[] = {data->m_hitReactionThreshold1, data->m_hitReactionThreshold2, data->m_hitReactionThreshold3};
	const UnsignedInt durations[] = {data->m_hitReactionLifeTimer1, data->m_hitReactionLifeTimer2, data->m_hitReactionLifeTimer3};
	const ModelConditionFlagType levels[] = {MODELCONDITION_HIT_LEVEL_1, MODELCONDITION_HIT_LEVEL_2, MODELCONDITION_HIT_LEVEL_3};
	for (Int index = 2; index >= 0; --index)
	{
		if (durations[index] == 0 || damage < thresholds[index])
			continue;
		if (m_remaining)
			object->clearModelConditionState(static_cast<ModelConditionFlagType>(m_level));
		m_level = levels[index];
		m_remaining = durations[index];
		object->setModelConditionState(MODELCONDITION_HIT_REACTION);
		object->setModelConditionState(levels[index]);
		if (wasReacting && RetailFileLayers::enabled())
			if (Drawable* drawable = object->getDrawable())
				drawable->requestRetailHitReactionRestart(TheGameLogic->getFrame());
		if (data->m_hitsParalyze)
			object->setDisabledUntil(DISABLED_PARALYZED, TheGameLogic->getFrame() + m_remaining);
		break;
	}
	return UPDATE_SLEEP_NONE;
}

void HitReactionBehavior::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferReal(&m_previousHealth);
	xfer->xferUnsignedInt(&m_remaining);
	xfer->xferInt(&m_level);
}

void HitReactionBehavior::xfer(Xfer* xfer)
{
	XferVersion version = 2;
	xfer->xferVersion(&version, 2);
	if (version == 1)
	{
		ObjectModule::xfer(xfer);
		return;
	}
	UpdateModule::xfer(xfer);
	xfer->xferReal(&m_previousHealth);
	xfer->xferUnsignedInt(&m_remaining);
	xfer->xferInt(&m_level);
}

void HitReactionBehavior::loadPostProcess()
{
	UpdateModule::loadPostProcess();
}

#if !RTS_GENERALS
void OathbreakersFadeAwayBehaviorModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	UpdateModuleData::buildFieldParse(p);
	static const FieldParse fields[] = {
		{ "FadeOutTime", INI::parseDurationUnsignedInt, nullptr, offsetof(OathbreakersFadeAwayBehaviorModuleData, m_frames) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

OathbreakersFadeAwayBehavior::~OathbreakersFadeAwayBehavior() = default;

Bool OathbreakersFadeAwayBehavior::begin(Object* object)
{
	auto* fade = static_cast<OathbreakersFadeAwayBehavior*>(object->findUpdateModule(NAMEKEY("OathbreakersFadeAwayBehavior")));
	if (!fade || object->isEffectivelyDead())
		return FALSE;
	if (fade->m_endFrame)
		return TRUE;

	const UnsignedInt frames = std::max(1u, fade->getOathbreakersFadeAwayBehaviorModuleData()->m_frames);
	fade->m_endFrame = TheGameLogic->getFrame() + frames;
	object->setModelConditionState(MODELCONDITION_OATH_FULLFILLED);
	object->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));
	if (HordeContain::get(object))
	{
		for (Object* member : *HordeContain::get(object)->getContainedItemsList())
			begin(member);
	}
	else
		TheGameLogic->fadeDrawableOut(object->getID(), frames);
	fade->setWakeFrame(object, UPDATE_SLEEP(frames));
	return TRUE;
}

UpdateSleepTime OathbreakersFadeAwayBehavior::update()
{
	const UnsignedInt now = TheGameLogic->getFrame();
	if (!m_endFrame || getObject()->isEffectivelyDead())
		return UPDATE_SLEEP_FOREVER;
	if (now < m_endFrame)
		return UPDATE_SLEEP(m_endFrame - now);
	TheGameLogic->destroyObject(getObject());
	return UPDATE_SLEEP_FOREVER;
}

void OathbreakersFadeAwayBehavior::crc(Xfer* xfer)
{
	UpdateModule::crc(xfer);
	xfer->xferUnsignedInt(&m_endFrame);
}

void OathbreakersFadeAwayBehavior::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	UpdateModule::xfer(xfer);
	xfer->xferUnsignedInt(&m_endFrame);
}

void OathbreakersFadeAwayBehavior::loadPostProcess() { UpdateModule::loadPostProcess(); }
#endif

#if !RTS_GENERALS
void CrushWarningModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	static const FieldParse fields[] =
	{
		{ "TimeBetweenUpdatesMS", INI::parseDurationUnsignedInt, nullptr, offsetof(CrushWarningModuleData, m_updateFrames) },
		{ "ScanAheadTimeMS", INI::parseDurationUnsignedInt, nullptr, offsetof(CrushWarningModuleData, m_scanAheadFrames) },
		{ "ScanHeight", INI::parseReal, nullptr, offsetof(CrushWarningModuleData, m_scanHeight) },
		{ "ScanWidth", INI::parseReal, nullptr, offsetof(CrushWarningModuleData, m_scanWidth) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	UpdateModuleData::buildFieldParse(p);
	p.add(fields);
}

namespace
{
#define crushBraceFrames (std::max(1u, static_cast<UnsignedInt>((LOGICFRAMES_PER_SECOND * 2) / 3)))
#define framesPerCrushTick (static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / RotwkDuration::FRAMES_PER_SECOND))

struct CrushWarningTarget
{
	Object* object = nullptr;
	Real distance = 0.0f;
};

Bool warnCrushTargets(const Object* crusher, const CrushWarningModuleData& data, CrushWarningTarget& nearest, UpdateSleepTime& sleep)
{
	const Int ticks = data.m_updateFrames / framesPerCrushTick;
	const Int delay = GameLogicRandomValue(ticks, ticks * 3 / 2) * framesPerCrushTick;
	sleep = UPDATE_SLEEP(std::max(1, delay));
	const auto* physics = crusher->getPhysics();
	if (!physics || physics->getIsStunned() || crusher->isEffectivelyDead() || crusher->isAirborneTarget())
		return FALSE;
	if (crusher->getCrusherLevel() + AttributeModifiers::value(crusher, AttributeModifierRules::CRUSHER_LEVEL) <= 0.0f)
		return FALSE;

	const Coord3D& velocity = *physics->getVelocity();
	const Real speed = WWMath::SqrtfOrigin(velocity.x * velocity.x + velocity.y * velocity.y);
	const auto* ai = crusher->getAI();
	const Real threshold = crusher->getTemplate()->getRotWKObjectData().minCrushVelocityPercent *
		AttributeModifiers::value(crusher, AttributeModifierRules::MINIMUM_CRUSH_VELOCITY);
	const Real ahead = speed * data.m_scanAheadFrames;
	if (ahead < 1.0f || (ai && speed < threshold * ai->getCurLocomotorSpeed()))
		return FALSE;

	const auto& geometry = crusher->getGeometryInfo();
	const Real angle = WWMath::Atan2Origin(velocity.y, velocity.x);
	Region2D bounds;
	geometry.get2DBounds({}, crusher->getOrientation() - angle, bounds);
	const Real width = data.m_scanWidth > 0.0f ? data.m_scanWidth : bounds.hi.y - bounds.lo.y;
	const Real height = data.m_scanHeight > 0.0f ? data.m_scanHeight : 3.0f * geometry.getMaxHeightAbovePosition();
	const Real length = ahead + bounds.hi.x - bounds.lo.x;
	const GeometryInfo corridor(GEOMETRY_BOX, FALSE, height, length * 0.5f, width * 0.5f);
	const Coord3D& start = *crusher->getPosition();
	const Real halfTime = data.m_scanAheadFrames * 0.5f;
	const Coord3D center = {start.x + velocity.x * halfTime, start.y + velocity.y * halfTime,
		start.z + velocity.z * halfTime - height / 3.0f};
	SimpleObjectIterator* iter = ThePartitionManager->iteratePotentialCollisions(&center, corridor, angle);
	MemoryPoolObjectHolder holder(iter);
	for (Object* victim = iter->first(); victim; victim = iter->next())
	{
		auto* victimAI = victim->getAI();
		if (victim == crusher || !victimAI || !crusher->canCrushOrSquish(victim))
			continue;
		const Real dx = victim->getPosition()->x - start.x;
		const Real dy = victim->getPosition()->y - start.y;
		const Real distance = (dx * velocity.x + dy * velocity.y) / speed;
		if (distance <= 0.0f)
			continue;
		if (!EmotionTrackerUpdate::signal(victim, EMOTION_BRACE, crusher))
			victimAI->braceForCrush(TheGameLogic->getFrame() + crushBraceFrames);
		if (!nearest.object || distance < nearest.distance ||
			(distance == nearest.distance && victim->getID() < nearest.object->getID()))
			nearest = { victim, distance };
		if (RetailTestCommands::tracesCombat())
			std::fprintf(stderr, "TEST crush warning frame=%u source=%u(%s) victim=%u(%s)\n",
				TheGameLogic->getFrame(), unsigned(crusher->getID()), crusher->getTemplate()->getName().str(),
				unsigned(victim->getID()), victim->getTemplate()->getName().str());
	}
	return TRUE;
}
}

UpdateSleepTime HordeNotifyTargetsOfImminentProbableCrushingUpdate::update()
{
	if (!RetailFileLayers::enabled())
		return UPDATE_SLEEP_FOREVER;
	const HordeContain* horde = HordeContain::get(getObject());
	if (!horde)
		return UPDATE_SLEEP_FOREVER;
	const auto& data = *getCrushWarningModuleData();
	const auto& contents = *horde->getContainedItemsList();
	std::vector<const Object*> members(contents.begin(), contents.end());
	const Coord3D& origin = *getObject()->getPosition();
	std::stable_sort(members.begin(), members.end(), [&](const Object* a, const Object* b) {
		return ThePartitionManager->getDistanceSquared(a, &origin, FROM_CENTER_2D) <
			ThePartitionManager->getDistanceSquared(b, &origin, FROM_CENTER_2D);
	});
	CrushWarningTarget nearest;
	UpdateSleepTime sleep = UPDATE_SLEEP(std::max(1u, data.m_updateFrames));
	for (const Object* member : members)
		if (warnCrushTargets(member, data, nearest, sleep))
			break;
	if (nearest.object)
		EmotionTrackerUpdate::signal(getObject(), EMOTION_PRE_CRUSH, nearest.object);
	return sleep;
}

UpdateSleepTime NotifyTargetsOfImminentProbableCrushingUpdate::update()
{
	if (!RetailFileLayers::enabled())
		return UPDATE_SLEEP_FOREVER;
	CrushWarningTarget nearest;
	UpdateSleepTime sleep;
	warnCrushTargets(getObject(), *getCrushWarningModuleData(), nearest, sleep);
	if (nearest.object)
		EmotionTrackerUpdate::signal(getObject(), EMOTION_PRE_CRUSH, nearest.object);
	return sleep;
}
#endif

StancesBehavior::StancesBehavior(Thing* thing, const ModuleData* data) :
	UpdateModule(thing, data),
	m_stance(AttributeModifierRules::STANCE_UNINITIALIZED)
{
}

StancesBehavior::~StancesBehavior() = default;

StancesBehavior* StancesBehavior::find(const Object* obj)
{
	if (!obj)
		return nullptr;
	static const NameKeyType key = NAMEKEY("StancesBehavior");
	for (BehaviorModule** module = obj->getBehaviorModules(); *module; ++module)
	{
		if ((*module)->getModuleNameKey() == key)
			return static_cast<StancesBehavior*>(*module);
	}
	return nullptr;
}

void StancesBehavior::onObjectCreated()
{
	if (getObject()->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY))
	{
		setWakeFrame(getObject(), UPDATE_SLEEP_NONE);
		return;
	}
	setStance(getStance());
	setWakeFrame(getObject(), UPDATE_SLEEP_FOREVER);
}

UpdateSleepTime StancesBehavior::update()
{
	if (getObject()->testStatus(OBJECT_STATUS_IS_LEAVING_FACTORY))
		return UPDATE_SLEEP_NONE;
	if (m_stance == AttributeModifierRules::STANCE_UNINITIALIZED)
		setStance(AttributeModifierRules::STANCE_BATTLE);
	return UPDATE_SLEEP_FOREVER;
}

Int StancesBehavior::getStance() const
{
	return m_stance == AttributeModifierRules::STANCE_UNINITIALIZED ? AttributeModifierRules::STANCE_BATTLE : m_stance;
}

Bool StancesBehavior::holdsGround(Int stance)
{
	return stance == AttributeModifierRules::STANCE_HOLD_GROUND ||
		stance == AttributeModifierRules::STANCE_HOLD_GROUND_MOVING ||
		stance == AttributeModifierRules::STANCE_PORCUPINE;
}

#if !RTS_GENERALS
const HordeContainModuleData::MeleeBehavior* StancesBehavior::getMeleeBehavior(Int stance) const
{
	const auto* data = TheAttributeModifierStore ?
		TheAttributeModifierStore->findStanceTemplate(getStancesBehaviorModuleData()->m_stanceTemplate) : nullptr;
	if (!data || stance < 0 || stance >= AttributeModifierRules::STANCE_COUNT || data->m_melee[stance].name.isEmpty())
		return nullptr;
	return &data->m_melee[stance];
}
#endif

const StancesBehavior* StancesBehavior::findForUnit(const Object* obj)
{
	const Object* container = obj ? obj->getContainedBy() : nullptr;
	return find(HordeContain::get(container) ? container : obj);
}

void StancesBehavior::onExplicitOrder(const Object* obj)
{
	if (!RetailFileLayers::enabled())
		return;
	if (StancesBehavior* stance = find(obj); stance && stance->getStance() == AttributeModifierRules::STANCE_HOLD_GROUND)
		stance->setStance(AttributeModifierRules::STANCE_HOLD_GROUND_MOVING);
}

void StancesBehavior::setStance(Int stance)
{
	if (stance <= AttributeModifierRules::STANCE_UNINITIALIZED || stance >= AttributeModifierRules::STANCE_COUNT)
		return;
	m_stance = stance;
#if !RTS_GENERALS
	if (!TheAttributeModifierStore)
		return;
	Object* self = getObject();
	const StanceTemplateData* stances = TheAttributeModifierStore->findStanceTemplate(getStancesBehaviorModuleData()->m_stanceTemplate);
	const AsciiString next = stances ? stances->m_modifiers[stance] : AsciiString::TheEmptyString;
	if (next == m_appliedModifier)
		return;
	if (m_appliedModifier.isNotEmpty())
		AttributeModifiers::remove(self, m_appliedModifier, AttributeModifiers::ownerOf(getObject(), getModuleTagNameKey()));
	m_appliedModifier = next;
	if (m_appliedModifier.isNotEmpty())
		AttributeModifiers::apply(self, m_appliedModifier, 0, 0, AttributeModifiers::ownerOf(getObject(), getModuleTagNameKey()));
#endif
}

void StancesBehavior::inheritStance(Int stance, const AsciiString& modifier, NameKeyType moduleTag)
{
	m_appliedModifier = modifier;
#if !RTS_GENERALS
	if (moduleTag != getModuleTagNameKey() && m_appliedModifier.isNotEmpty())
	{
		AttributeModifiers::remove(getObject(), m_appliedModifier, AttributeModifiers::ownerOf(getObject(), moduleTag));
		m_appliedModifier.clear();
	}
#endif
	setStance(stance);
}

void StancesBehavior::crc(Xfer* xfer)
{
	BehaviorModule::crc(xfer);
	xfer->xferInt(&m_stance);
}

void StancesBehavior::xfer(Xfer* xfer)
{
	XferVersion currentVersion = 2;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	if (version >= 2)
		UpdateModule::xfer(xfer);
	else
		BehaviorModule::xfer(xfer);
	xfer->xferInt(&m_stance);
	xfer->xferAsciiString(&m_appliedModifier);
}

void StancesBehavior::loadPostProcess()
{
	BehaviorModule::loadPostProcess();
}
