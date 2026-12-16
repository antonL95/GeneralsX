#include "PreRTS.h"

#include <algorithm>
#include <vector>

#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameLogic/HordeEntryRules.h"
#include "GameLogic/AI.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RetailHordeTransport.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"
#include "WWMath/wwmath.h"

namespace
{
void placeHordeAtPosition(Object* hordeObj, const Coord3D& anchorPos, Real angle)
{
	hordeObj->setPosition(&anchorPos);
	hordeObj->setOrientation(angle);
	const HordeContain* horde = HordeContain::get(hordeObj);
	if (!horde)
		return;
	for (Object* member : *horde->getContainedItemsList())
	{
		if (!member || member->isEffectivelyDead())
			continue;
		const Coord3D slotPos = horde->getMemberPosition(member->getID(), FALSE);
		member->setPosition(&slotPos);
		member->setOrientation(angle);
	}
}

void syncHordeToContainer(Object* container, Object* rider, Bool enclosing)
{
	if (!container || !rider)
		return;
	const Coord3D* pos = container->getPosition();
	rider->setPosition(pos);
	const HordeContain* horde = HordeContain::get(rider);
	if (!horde)
		return;
	const OpenContain* openContain = container->getContain() ? container->getContain()->asOpenContain() : nullptr;
	const auto* prefixes = openContain ? &openContain->getRetailOpenContainData()->m_passengerBonePrefixes : nullptr;
	struct BoneGroup
	{
		KindOfMaskType kindOf;
		std::vector<Coord3D> positions;
		std::size_t used = 0;
	};
	std::vector<BoneGroup> groups;
	if (!enclosing && prefixes)
	{
		const Int maxBones = horde->getContainCount();
		for (const auto& prefix : *prefixes)
		{
			BoneGroup group;
			group.kindOf = prefix.kindOf;
			group.positions.resize(maxBones);
			const Int found = container->getMultiLogicalBonePosition(
				prefix.bonePrefix.str(), maxBones, group.positions.data(), nullptr);
			if (found > 0)
			{
				group.positions.resize(found);
				groups.push_back(std::move(group));
			}
		}
	}
	for (Object* member : *horde->getContainedItemsList())
	{
		if (!member || member->isEffectivelyDead())
			continue;
		const Coord3D* memberPos = pos;
		for (BoneGroup& group : groups)
		{
			if (group.used == group.positions.size() || !member->isAnyKindOf(group.kindOf))
				continue;
			memberPos = &group.positions[group.used++];
			break;
		}
		member->setPosition(memberPos);
	}
}

Bool hasNonZeroOffset(const Coord3D& offset)
{
	return offset.x != 0.0f || offset.y != 0.0f || offset.z != 0.0f;
}

Coord3D transformOffsetToWorld(const Object* container, const Coord3D& offset)
{
	Vector3 local(offset.x, offset.y, offset.z);
	Vector3 world;
	const Matrix3D* mtx = container->getTransformMatrix();
	Matrix3D::Transform_Vector(*mtx, local, &world);
	Coord3D result;
	result.x = world.X;
	result.y = world.Y;
	result.z = TheTerrainLogic->getGroundHeight(world.X, world.Y);
	return result;
}
}

Bool damageRetailHordePassengers(Object* passenger, ObjectID source, Real fraction, DeathType deathType)
{
	const HordeContain* horde = HordeContain::get(passenger);
	if (!horde)
		return FALSE;

	const ContainedItemsList members = *horde->getContainedItemsList();
	for (Object* member : members)
	{
		if (!member || member->isEffectivelyDead())
			continue;
		DamageInfo damage;
		damage.in.m_damageType = DAMAGE_UNRESISTABLE;
		damage.in.m_deathType = deathType;
		damage.in.m_sourceID = source;
		damage.in.m_amount = member->getBodyModule()->getMaxHealth() * fraction;
		member->attemptDamage(&damage);
		if (fraction == 1.0f && !member->isEffectivelyDead())
			member->kill();
	}
	return TRUE;
}

void HordeTransportContainModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	TransportContainModuleData::buildFieldParse(p);
}

HordeTransportContain::HordeTransportContain(Thing* thing, const ModuleData* data) : TransportContain(thing, data)
{
}

HordeTransportContain::~HordeTransportContain() = default;

Bool HordeTransportContain::isValidContainerFor(const Object* rider, Bool checkCapacity) const
{
	if (!rider)
		return FALSE;
	return TransportContain::isValidContainerFor(rider, checkCapacity);
}

Bool HordeTransportContain::isEnclosingContainerFor(const Object* obj) const
{
	return getHordeTransportContainModuleData()->m_objectStatusOfContained.test(OBJECT_STATUS_ENCLOSED);
}

void HordeTransportContain::positionContainedHordes()
{
	Object* self = getObject();
	if (!self || self->isEffectivelyDead())
		return;
	for (Object* rider : getContainList())
	{
		if (!rider || rider->isEffectivelyDead())
			continue;
		syncHordeToContainer(self, rider, isEnclosingContainerFor(rider));
	}
}

void HordeTransportContain::releaseHordeMembers(Object* rider)
{
	const HordeContain* horde = HordeContain::get(rider);
	if (!horde)
		return;
	for (Object* member : *horde->getContainedItemsList())
	{
		if (!member)
			continue;
		member->clearDisabled(DISABLED_HELD);
		if (AIUpdateInterface* ai = member->getAI())
			ai->aiIdle(CMD_FROM_AI);
	}
	placeHordeAtPosition(rider, *rider->getPosition(), rider->getOrientation());
}

void HordeTransportContain::containReactToTransformChange()
{
	TransportContain::containReactToTransformChange();
	positionContainedHordes();
}

UpdateSleepTime HordeTransportContain::update()
{
	const UpdateSleepTime result = TransportContain::update();
	positionContainedHordes();
	return result;
}

void HordeTransportContain::onContaining(Object* rider, Bool wasSelected)
{
	TransportContain::onContaining(rider, wasSelected);
	if (!rider)
		return;
	if (const HordeContain* horde = HordeContain::get(rider))
	{
		for (Object* member : *horde->getContainedItemsList())
		{
			if (!member || member->isEffectivelyDead())
				continue;
			member->setDisabled(DISABLED_HELD);
		}
	}
	syncHordeToContainer(getObject(), rider, isEnclosingContainerFor(rider));
}

void HordeTransportContain::onRemoving(Object* rider)
{
	TransportContain::onRemoving(rider);
	if (!rider)
		return;
	releaseHordeMembers(rider);
}

void HordeTransportContain::exitObjectViaDoor(Object* exitObj, ExitDoorType exitDoor)
{
	TransportContain::exitObjectViaDoor(exitObj, exitDoor);
	if (!exitObj)
		return;
	const HordeContain* horde = HordeContain::get(exitObj);
	if (!horde)
		return;
	const Coord3D anchorPos = *exitObj->getPosition();
	const Real angle = exitObj->getOrientation();
	placeHordeAtPosition(exitObj, anchorPos, angle);
	Pathfinder* pathfinder = TheAI ? TheAI->pathfinder() : nullptr;
	for (Object* member : *horde->getContainedItemsList())
	{
		if (!member || member->isEffectivelyDead())
			continue;
		member->setLayer(exitObj->getLayer());
		Coord3D memberPos = *member->getPosition();
		const AIUpdateInterface* memberAI = member->getAI();
		const Locomotor* memberLoco = memberAI ? memberAI->getCurLocomotor() : nullptr;
		const Bool invalidPos = (TheTerrainLogic && TheTerrainLogic->isUnderwater(memberPos.x, memberPos.y))
			|| (pathfinder && memberLoco && !pathfinder->validMovementTerrain(member->getLayer(), memberLoco, &memberPos));
		if (invalidPos)
			memberPos = anchorPos;
		else if (TheTerrainLogic)
			memberPos.z = TheTerrainLogic->getLayerHeight(memberPos.x, memberPos.y, member->getLayer());
		member->setPosition(&memberPos);
	}
}

Bool HordeTransportContain::isPassengerAllowedToFire(ObjectID id) const
{
	if (getHordeTransportContainModuleData()->m_objectStatusOfContained.test(OBJECT_STATUS_CAN_ATTACK))
		return TRUE;
	return TransportContain::isPassengerAllowedToFire(id);
}

void HordeTransportContain::crc(Xfer* xfer)
{
	TransportContain::crc(xfer);
}

void HordeTransportContain::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	TransportContain::xfer(xfer);
}

void HordeTransportContain::loadPostProcess()
{
	TransportContain::loadPostProcess();
}

void HordeGarrisonContainModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	GarrisonContainModuleData::buildFieldParse(p);
	static const FieldParse fields[] = {
		{ "ExitDelay", INI::parseDurationUnsignedInt, nullptr, offsetof(HordeGarrisonContainModuleData, m_exitDelay) },
		{ "MaxHordeCapacity", INI::parseInt, nullptr, offsetof(HordeGarrisonContainModuleData, m_maxHordeCapacity) },
		{ "EntryOffset", INI::parseCoord3D, nullptr, offsetof(HordeGarrisonContainModuleData, m_entryOffset) },
		{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof(HordeGarrisonContainModuleData, m_entryPosition) },
		{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof(HordeGarrisonContainModuleData, m_exitOffset) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

HordeGarrisonContain::HordeGarrisonContain(Thing* thing, const ModuleData* data) : GarrisonContain(thing, data)
{
}

HordeGarrisonContain::~HordeGarrisonContain() = default;

Bool HordeGarrisonContain::isValidContainerFor(const Object* obj, Bool checkCapacity) const
{
	if (!obj)
		return FALSE;
	if (isMemberWalkingIn(obj))
		return TRUE;
	if (checkCapacity && HordeContain::get(obj) && isHordePlaceTaken(obj))
		return FALSE;
	return GarrisonContain::isValidContainerFor(obj, checkCapacity);
}

Bool HordeGarrisonContain::holdsReservation(ObjectID id) const
{
	const Object* horde = TheGameLogic->findObjectByID(id);
	if (!horde || horde->isEffectivelyDead() || horde->isDestroyed() || horde->getContainedBy() == getObject())
		return FALSE;
	AIUpdateInterface* ai = const_cast<Object*>(horde)->getAI();
	return ai && ai->getEnterTarget() == getObject();
}

Bool HordeGarrisonContain::isHordePlaceTaken(const Object* horde) const
{
	const auto* data = getHordeGarrisonContainModuleData();
	const Int places = data->m_maxHordeCapacity > 0 ? data->m_maxHordeCapacity : data->m_containMax;
	Int inside = 0;
	for (const Object* existing : getContainList())
	{
		if (existing != horde && HordeContain::get(existing))
			++inside;
	}
	const auto reserved = std::count_if(m_reservedHordes.begin(), m_reservedHordes.end(),
		[this, horde](ObjectID id) { return id != horde->getID() && holdsReservation(id); });
	return !HordeEntryRules::hasHordePlace(inside, static_cast<Int>(reserved), places);
}

void HordeGarrisonContain::reserveHordePlace(const Object* horde)
{
	std::erase_if(m_reservedHordes, [this, horde](ObjectID id) { return id == horde->getID() || !holdsReservation(id); });
	m_reservedHordes.push_back(horde->getID());
}

void HordeGarrisonContain::takeArrivingHorde(Object* horde)
{
	const HordeContain* contents = HordeContain::get(horde);
	const CommandSourceType source = horde->getAI()->getLastCommandSource();
	m_arrivingHorde = horde->getID();
	addToContain(horde);
	m_arrivingHorde = INVALID_ID;
	if (horde->getContainedBy() != getObject())
		return;
	std::erase(m_reservedHordes, horde->getID());
	const Bool enclosing = isEnclosingContainerFor(horde);
	for (Object* member : *contents->getContainedItemsList())
	{
		if (!member->getAI())
			continue;
		if (enclosing)
			addOrRemoveObjFromWorld(member, TRUE);
		member->clearDisabled(DISABLED_HELD);
		m_walkingMembers.push_back(member->getID());
		member->getAI()->aiEnter(getObject(), source);
	}
}

Bool HordeGarrisonContain::isMemberWalkingIn(const Object* member) const
{
	return std::find(m_walkingMembers.begin(), m_walkingMembers.end(), member->getID()) != m_walkingMembers.end();
}

void HordeGarrisonContain::takeWalkingMember(Object* member)
{
	std::erase(m_walkingMembers, member->getID());
	member->setPosition(getObject()->getPosition());
	if (PhysicsBehavior* physics = member->getPhysics())
		physics->resetDynamicPhysics();
	member->clearModelConditionState(MODELCONDITION_MOVING);
	if (isEnclosingContainerFor(member->getContainedBy()))
		addOrRemoveObjFromWorld(member, FALSE);
	member->setDisabled(DISABLED_HELD);
	if (m_walkingMembers.empty())
		finishWalkIn();
}

void HordeGarrisonContain::finishWalkIn()
{
	for (Object* rider : getContainList())
		if (HordeContain::get(rider))
			rider->setPosition(getObject()->getPosition());
}

UpdateSleepTime HordeGarrisonContain::update()
{
	const UpdateSleepTime sleep = GarrisonContain::update();
	if (!m_walkingMembers.empty())
	{
		std::erase_if(m_walkingMembers, [](ObjectID id) {
			const Object* member = TheGameLogic->findObjectByID(id);
			return !member || member->isEffectivelyDead() || member->isDestroyed();
		});
		if (m_walkingMembers.empty())
			finishWalkIn();
	}
	return sleep;
}

Bool HordeGarrisonContain::isEnclosingContainerFor(const Object* obj) const
{
	return getHordeGarrisonContainModuleData()->m_objectStatusOfContained.test(OBJECT_STATUS_ENCLOSED);
}

const Coord3D* HordeGarrisonContain::getHordeEntryOffset() const
{
	const Coord3D& offset = getHordeGarrisonContainModuleData()->m_entryOffset;
	return hasNonZeroOffset(offset) ? &offset : nullptr;
}

Bool HordeGarrisonContain::isExitBusy() const
{
	return TheGameLogic->getFrame() < m_frameExitNotBusy;
}

Bool HordeGarrisonContain::isPassengerAllowedToFire(ObjectID id) const
{
	return getHordeGarrisonContainModuleData()->m_objectStatusOfContained.test(OBJECT_STATUS_CAN_ATTACK) &&
		GarrisonContain::isPassengerAllowedToFire(id);
}

void HordeGarrisonContain::positionHordeAtContainer(Object* obj)
{
	syncHordeToContainer(getObject(), obj, isEnclosingContainerFor(obj));
}

void HordeGarrisonContain::releaseHordeMembers(Object* obj)
{
	const HordeContain* horde = HordeContain::get(obj);
	if (!horde)
		return;
	for (Object* member : *horde->getContainedItemsList())
	{
		if (!member)
			continue;
		if (AIUpdateInterface* ai = member->getAI())
			ai->aiIdle(CMD_FROM_AI);
		if (PhysicsBehavior* physics = member->getPhysics())
			physics->resetDynamicPhysics();
		member->clearModelConditionState(MODELCONDITION_MOVING);
		member->clearDisabled(DISABLED_HELD);
	}
}

void HordeGarrisonContain::onContaining(Object* obj, Bool wasSelected)
{
	GarrisonContain::onContaining(obj, wasSelected);
	if (!obj || obj->getID() == m_arrivingHorde)
		return;
	positionHordeAtContainer(obj);
}

void HordeGarrisonContain::onRemoving(Object* obj)
{
	GarrisonContain::onRemoving(obj);
	if (!obj)
		return;
	const auto* data = getHordeGarrisonContainModuleData();
	m_frameExitNotBusy = TheGameLogic->getFrame() + data->m_exitDelay;
	if (const HordeContain* horde = HordeContain::get(obj))
		for (const Object* member : *horde->getContainedItemsList())
			std::erase(m_walkingMembers, member->getID());
	releaseHordeMembers(obj);
	if (getObject()->isEffectivelyDead() && !obj->isEffectivelyDead())
		placeHordeAtPosition(obj, transformOffsetToWorld(getObject(), data->m_exitOffset), getObject()->getOrientation());
}

void HordeGarrisonContain::exitObjectViaDoor(Object* exitObj, ExitDoorType exitDoor)
{
	if (!exitObj || exitObj->getContainedBy() != getObject())
		return;
	removeFromContain(exitObj);
	const auto* data = getHordeGarrisonContainModuleData();
	const Object* self = getObject();
	const Coord3D& offset = hasNonZeroOffset(data->m_exitOffset) ? data->m_exitOffset : data->m_entryOffset;
	Coord3D exitPos = transformOffsetToWorld(self, offset);
	if (!hasNonZeroOffset(offset))
	{
		if (AIUpdateInterface* ai = exitObj->getAI())
			TheAI->pathfinder()->adjustToPossibleDestination(exitObj, ai->getLocomotorSet(), &exitPos);
	}

	if (PhysicsBehavior* physics = exitObj->getPhysics())
		physics->resetDynamicPhysics();
	placeHordeAtPosition(exitObj, exitPos, self->getOrientation());
	TheAI->pathfinder()->addObjectToPathfindMap(exitObj);
	recalcApparentControllingPlayer();
}

void HordeGarrisonContain::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{ "horde-garrison-exit", [this](Xfer* x) { x->xferUnsignedInt(&m_frameExitNotBusy); }, [this] { m_frameExitNotBusy = 0; } }
	});
}

void HordeGarrisonContain::crc(Xfer* xfer)
{
	GarrisonContain::crc(xfer);
	xferRetailBlocks(xfer, TRUE);
	xfer->xferSTLObjectIDVector(&m_reservedHordes);
	xfer->xferSTLObjectIDVector(&m_walkingMembers);
}

void HordeGarrisonContain::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	GarrisonContain::xfer(xfer);
	xferRetailBlocks(xfer, version >= 1);
	xfer->xferSTLObjectIDVector(&m_reservedHordes);
	xfer->xferSTLObjectIDVector(&m_walkingMembers);
}

void HordeGarrisonContain::loadPostProcess()
{
	GarrisonContain::loadPostProcess();
}

void EvacuateDamageModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	DamageModuleData::buildFieldParse(p);
	static const FieldParse fields[] = {
		{ "WeaponThatCausesEvacuation", INI::parseAsciiString, nullptr, offsetof(EvacuateDamageModuleData, m_weaponThatCausesEvacuation) },
		{ "DamageTypeToTrack", INI::parseIndexList, DamageTypeFlags::getBitNames(), offsetof(EvacuateDamageModuleData, m_damageTypeToTrack) },
		{ "DamageToPanicThreshold", INI::parsePercentToReal, nullptr, offsetof(EvacuateDamageModuleData, m_damageToPanicThreshold) },
		{ "TrackingTimeSpan", INI::parseDurationUnsignedInt, nullptr, offsetof(EvacuateDamageModuleData, m_trackingTimeSpan) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(fields);
}

EvacuateDamage::EvacuateDamage(Thing* thing, const ModuleData* data) : DamageModule(thing, data)
{
}

EvacuateDamage::~EvacuateDamage() = default;

void EvacuateDamage::evacuateContainer()
{
	ContainModuleInterface* contain = getObject()->getContain();
	if (!contain || contain->getContainCount() == 0)
		return;
	contain->orderAllPassengersToExit(CMD_FROM_AI, FALSE);
}

void EvacuateDamage::onDamage(DamageInfo* damageInfo)
{
	if (!damageInfo)
		return;
	const auto* data = getEvacuateDamageModuleData();
	if (!data->m_weaponThatCausesEvacuation.isEmpty())
	{
		if (damageInfo->retailWeaponName.compareNoCase(data->m_weaponThatCausesEvacuation) == 0)
		{
			evacuateContainer();
			return;
		}
	}

	if (data->m_damageTypeToTrack < DAMAGE_NUM_TYPES &&
		damageInfo->in.m_damageType == data->m_damageTypeToTrack &&
		data->m_damageToPanicThreshold > 0.0f &&
		damageInfo->out.m_actualDamageDealt > 0.0f)
	{
		const BodyModuleInterface* body = getObject()->getBodyModule();
		if (!body || body->getMaxHealth() <= 0.0f)
			return;
		const UnsignedInt now = TheGameLogic->getFrame();
		m_trackedDamage.push_back({ now, damageInfo->out.m_actualDamageDealt });
		const UnsignedInt cutoff = now > data->m_trackingTimeSpan ? now - data->m_trackingTimeSpan : 0;
		m_trackedDamage.erase(
			std::remove_if(m_trackedDamage.begin(), m_trackedDamage.end(),
				[cutoff](const TrackedDamage& entry) { return entry.frame < cutoff; }),
			m_trackedDamage.end());
		Real total = 0.0f;
		for (const TrackedDamage& entry : m_trackedDamage)
			total += entry.amount;
		if (total >= body->getMaxHealth() * data->m_damageToPanicThreshold)
		{
			m_trackedDamage.clear();
			evacuateContainer();
		}
	}
}

void EvacuateDamage::xferRetailBlocks(Xfer* xfer, Bool present)
{
	RetailSaveBlocks::transferSection(xfer, xfer->getXferMode() == XFER_LOAD, present, {
		{ "evacuate-tracked", [this](Xfer* x) {
			UnsignedInt count = static_cast<UnsignedInt>(m_trackedDamage.size());
			x->xferUnsignedInt(&count);
			if (x->getXferMode() == XFER_LOAD)
				m_trackedDamage.resize(count);
			for (UnsignedInt i = 0; i < count; ++i)
			{
				x->xferUnsignedInt(&m_trackedDamage[i].frame);
				x->xferReal(&m_trackedDamage[i].amount);
			}
		}, [this] { m_trackedDamage.clear(); } }
	});
}

void EvacuateDamage::crc(Xfer* xfer)
{
	DamageModule::crc(xfer);
	xferRetailBlocks(xfer, TRUE);
}

void EvacuateDamage::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	DamageModule::xfer(xfer);
	xferRetailBlocks(xfer, version >= 1);
}

void EvacuateDamage::loadPostProcess()
{
	DamageModule::loadPostProcess();
}

void HordeTransportContainDamageModuleData::buildFieldParse(MultiIniFieldParse& p)
{
	DamageModuleData::buildFieldParse(p);
}

HordeTransportContainDamage::HordeTransportContainDamage(Thing* thing, const ModuleData* data) : DamageModule(thing, data)
{
}

HordeTransportContainDamage::~HordeTransportContainDamage() = default;

void HordeTransportContainDamage::onDamage(DamageInfo* damageInfo)
{
	if (!damageInfo || damageInfo->out.m_actualDamageDealt <= 0.0f)
		return;
	Object* self = getObject();
	const BodyModuleInterface* body = self ? self->getBodyModule() : nullptr;
	ContainModuleInterface* contain = self ? self->getContain() : nullptr;
	if (!body || !contain)
		return;
	const Real maxHealth = body->getMaxHealth();
	if (maxHealth <= 0.0f)
		return;
	const Real health = std::max(0.0f, body->getHealth());
	const Real oldHealth = std::min(maxHealth, health + damageInfo->out.m_actualDamageDealt);

	std::vector<ObjectID> victimsToKill;
	for (Object* passenger : *contain->getContainedItemsList())
	{
		if (!passenger || passenger->isEffectivelyDead())
			continue;
		const HordeContain* horde = HordeContain::get(passenger);
		if (!horde)
			continue;
		const Int currentCount = static_cast<Int>(horde->getContainCount());
		const Int maxCount = horde->getContainMax();
		if (currentCount <= 1 || maxCount <= 0)
			continue;
		const Int oldExpected = std::min(maxCount, static_cast<Int>(WWMath::Floor((oldHealth / maxHealth) * static_cast<Real>(maxCount))) + 1);
		const Int newExpected = std::min(maxCount, static_cast<Int>(WWMath::Floor((health / maxHealth) * static_cast<Real>(maxCount))) + 1);
		if (newExpected >= currentCount || oldExpected <= newExpected)
			continue;
		Int toKill = std::min(oldExpected - newExpected, currentCount - newExpected);
		for (Object* member : *horde->getContainedItemsList())
		{
			if (toKill <= 0)
				break;
			if (!member || member->isEffectivelyDead())
				continue;
			victimsToKill.push_back(member->getID());
			--toKill;
		}
	}
	for (ObjectID id : victimsToKill)
	{
		if (Object* victim = TheGameLogic->findObjectByID(id))
		{
			if (!victim->isEffectivelyDead())
				victim->kill();
		}
	}
}

void HordeTransportContainDamage::crc(Xfer* xfer)
{
	DamageModule::crc(xfer);
}

void HordeTransportContainDamage::xfer(Xfer* xfer)
{
	XferVersion version = 1;
	xfer->xferVersion(&version, 1);
	DamageModule::xfer(xfer);
}

void HordeTransportContainDamage::loadPostProcess()
{
	DamageModule::loadPostProcess();
}
