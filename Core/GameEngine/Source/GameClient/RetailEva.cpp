#include "PreRTS.h"
#include "Common/AudioRandomValue.h"
#include "fixed_clock_compat.h"

#include "GameClient/RetailEva.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <deque>
#include <map>
#include <set>
#include <utility>

#include "Common/AudioEventRTS.h"
#include "Common/GameAudio.h"
#include "Common/GameUtility.h"
#include "GameClient/ClientRandomValue.h"
#include "Common/INI.h"
#include "Common/Overridable.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/SpecialPower.h"
#include "Common/Radar.h"
#include "Common/RetailFileLayers.h"
#include "Common/RetailSaveBlocks.h"
#include "Common/SpecialPowerINI.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Damage.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/ObjectIter.h"
#include "Common/Xfer.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicEvents.h"
#include "GameLogic/Module/CastleBehavior.h"
#include "GameLogic/Module/RotwkParseOnlyModules.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#if !RTS_GENERALS
#include "GameLogic/Module/HordeContain.h"
#include "GameLogic/Module/SlavedUpdate.h"
#endif

namespace
{
struct SideSound
{
	AsciiString side;
	std::vector<AsciiString> sounds;
};

struct Event
{
	UnsignedInt priority = 5;
	UnsignedInt repeat = 0;
	UnsignedInt expiration = 0;
	UnsignedInt delay = 0;
	UnsignedInt quiet = 0;
	Bool fromBase = FALSE;
	Bool jumpTo = TRUE;
	std::vector<AsciiString> blocks;
	std::vector<SideSound> sides;
};

struct EventDefinition : Overridable
{
	MEMORY_POOL_GLUE_WITH_EXPLICIT_CREATE(EventDefinition, "RetailEvaEventDefinition", 32, 16)

public:
	explicit EventDefinition(Event&& event) : data(std::move(event)) {}

	const Event& effective() const { return static_cast<const EventDefinition*>(getFinalOverride())->data; }

	Event data;
};

EMPTY_DTOR(EventDefinition)

struct Pending
{
	const Event *event;
	AsciiString name;
	UnsignedInt frame;
	Coord3D position;
	Bool positioned;
};

struct Settings
{
	Real sightRange = 0;
	UnsignedInt enemyCampTimeout = 0;
	UnsignedInt friendlyCampTimeout = 0;
	UnsignedInt jumpKeep = 0;
	UnsignedInt jumpReset = 0;
	Real jumpDistance = 0;
};

struct PlayedEvent
{
	UnsignedInt frame;
	Coord3D position;
	Bool positioned;
};

struct KillWindow
{
	std::deque<UnsignedInt> frames;
	Coord3D position{};

	void expire(UnsignedInt now, UnsignedInt duration)
	{
		while (!frames.empty() && now - frames.front() > duration)
			frames.pop_front();
	}
};

struct ScoredKillAnnouncer
{
	AsciiString name;
	AsciiString event;
	Bool byLocal = FALSE;
	Bool againstLocal = FALSE;
	UnsignedInt minimumCount = 0;
	UnsignedInt maximumAge = 0;
	SpecialPowerObjectFilter filter;
	std::array<KillWindow, MAX_PLAYER_COUNT> kills;
};

EventDefinition* s_defaults = nullptr;
std::vector<ScoredKillAnnouncer> s_defaultScoredKills;
std::vector<ScoredKillAnnouncer> s_scoredKills;
std::map<AsciiString, EventDefinition*> s_events;
std::vector<Pending> s_pending;
std::map<AsciiString, UnsignedInt> s_lastPlayed;
std::map<AsciiString, UnsignedInt> s_cooldownExtensions;
std::map<AsciiString, PlayedEvent> s_playedEvents;
AudioEventRTS s_speech;
UnsignedInt s_quietUntil = 0;
std::map<std::pair<ObjectID, UnsignedInt>, const SpecialPowerTemplate *> s_recharging;
std::set<ObjectID> s_seenRings;
std::set<ObjectID> s_seenEnemies;
std::set<ObjectID> s_rubbleMembers;
std::map<ObjectID, std::map<Int, UnsignedInt>> s_campDamage;
std::map<ObjectID, UnsignedInt> s_secondDamageDeadlines;
Settings s_settings;
Settings s_defaultSettings;
const Player *s_viewer = nullptr;

void parseSideSound(INI *ini, void *, void *store, const void *)
{
	static const FieldParse fields[] = {
		{ "Side", INI::parseAsciiString, nullptr, offsetof(SideSound, side) },
		{ "Sound", INI::parseSoundsList, nullptr, offsetof(SideSound, sounds) },
		{ "Sounds", INI::parseSoundsList, nullptr, offsetof(SideSound, sounds) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	auto &sides = *static_cast<std::vector<SideSound> *>(store);
	SideSound sound;
	ini->initFromINI(&sound, fields);
	sides.push_back(sound);
}

const SideSound *findSound(const Event &event, const Player &player)
{
	AsciiString templateSide = "Player";
	templateSide.concat(player.getSide());
	const PlayerTemplate *playerTemplate = player.getPlayerTemplate();
	const AsciiString baseSide = playerTemplate ? playerTemplate->getBaseSide() : AsciiString();
	for (const AsciiString &side : {player.getSide(), baseSide, templateSide, AsciiString("Default")})
	{
		if (side.isEmpty())
			continue;
		for (auto it = event.sides.rbegin(); it != event.sides.rend(); ++it)
		{
			if (it->side.compareNoCase(side) == 0)
				return &*it;
		}
	}
	return nullptr;
}

RadarEventType radarType(RetailEva::Ping ping)
{
	switch (ping)
	{
		case RetailEva::Ping::Attack: return RADAR_EVENT_UNDER_ATTACK;
		case RetailEva::Ping::Generic: return RADAR_EVENT_CONSTRUCTION;
		case RetailEva::Ping::JumpOnly: return RADAR_EVENT_FAKE;
		case RetailEva::Ping::Upgrade: return RADAR_EVENT_UPGRADE;
		case RetailEva::Ping::OneRing: return RADAR_EVENT_ONE_RING;
		default: return RADAR_EVENT_INVALID;
	}
}

AsciiString eventKey(AsciiString name)
{
	name.toLower();
	return name;
}

const Event* findEvent(const AsciiString& key)
{
	const auto entry = s_events.find(key);
	return entry != s_events.end() && entry->second ? &entry->second->effective() : nullptr;
}

UnsignedInt cooldownEnd(const AsciiString& key, const Event& event)
{
	UnsignedInt end = 0;
	const auto last = s_lastPlayed.find(key);
	if (last != s_lastPlayed.end())
		end = last->second + event.repeat;
	const auto extension = s_cooldownExtensions.find(key);
	if (extension != s_cooldownExtensions.end())
		end = std::max(end, extension->second);
	return end;
}

void markPlayed(const AsciiString& key, UnsignedInt frame)
{
	s_lastPlayed[key] = frame;
	s_cooldownExtensions.erase(key);
}

void resetScoredKills()
{
	for (auto& rule : s_scoredKills)
		rule.kills = {};
}

void resetRuntimeState()
{
	s_pending.clear();
	s_playedEvents.clear();
	s_recharging.clear();
	s_seenRings.clear();
	s_seenEnemies.clear();
	s_rubbleMembers.clear();
	s_quietUntil = 0;
}

void resetPlayback()
{
	resetRuntimeState();
	s_lastPlayed.clear();
	s_cooldownExtensions.clear();
	s_viewer = nullptr;
	s_speech.setPlayingHandle(0);
}

void updateScoredKills(const Player& player, UnsignedInt frame)
{
	for (auto& rule : s_scoredKills)
	{
		if (!rule.minimumCount)
			continue;
		UnsignedInt count = 0;
		for (auto& window : rule.kills)
		{
			window.expire(frame, rule.maximumAge);
			const UnsignedInt remaining = rule.minimumCount - count;
			if (window.frames.size() >= remaining)
			{
				RetailEva::queue(&player, rule.event, &window.position);
				break;
			}
			count += static_cast<UnsignedInt>(window.frames.size());
		}
	}
}

void transferKillWindows(Xfer* xfer, std::array<KillWindow, MAX_PLAYER_COUNT>& windows)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	for (auto& window : windows)
	{
		UnsignedInt count = static_cast<UnsignedInt>(window.frames.size());
		xfer->xferUnsignedInt(&count);
		if (!count)
			continue;
		xfer->xferCoord3D(&window.position);
		if (loading)
		{
			for (UnsignedInt i = 0; i < count; ++i)
			{
				UnsignedInt frame;
				xfer->xferUnsignedInt(&frame);
				window.frames.push_back(frame);
			}
		}
		else
			for (auto& frame : window.frames)
				xfer->xferUnsignedInt(&frame);
	}
}

void transferScoredKillRule(Xfer* xfer, ScoredKillAnnouncer& rule)
{
	transferKillWindows(xfer, rule.kills);

	const AsciiString key = eventKey(rule.event);
	const auto last = s_lastPlayed.find(key);
	Bool played = last != s_lastPlayed.end();
	UnsignedInt frame = played ? last->second : 0;
	xfer->xferBool(&played);
	if (played)
	{
		xfer->xferUnsignedInt(&frame);
		if (xfer->getXferMode() == XFER_LOAD)
			s_lastPlayed[key] = frame;
	}
}

void transferObjectIDSet(Xfer* xfer, std::set<ObjectID>& ids)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	UnsignedInt count = static_cast<UnsignedInt>(ids.size());
	xfer->xferUnsignedInt(&count);
	if (loading)
	{
		ids.clear();
		for (UnsignedInt i = 0; i < count; ++i)
		{
			ObjectID id = INVALID_ID;
			xfer->xferObjectID(&id);
			if (id != INVALID_ID)
				ids.insert(id);
		}
		return;
	}
	for (ObjectID id : ids)
		xfer->xferObjectID(&id);
}

void transferRuntimeState(Xfer* xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (loading)
	{
		resetRuntimeState();
		s_lastPlayed.clear();
	}

	xfer->xferUnsignedInt(&s_quietUntil);

	UnsignedInt lastPlayedCount = static_cast<UnsignedInt>(s_lastPlayed.size());
	xfer->xferUnsignedInt(&lastPlayedCount);
	if (loading)
	{
		for (UnsignedInt i = 0; i < lastPlayedCount; ++i)
		{
			AsciiString key;
			UnsignedInt frame = 0;
			xfer->xferAsciiString(&key);
			xfer->xferUnsignedInt(&frame);
			if (key.isNotEmpty())
				s_lastPlayed[key] = frame;
		}
	}
	else
	{
		for (const auto& entry : s_lastPlayed)
		{
			AsciiString key = entry.first;
			UnsignedInt frame = entry.second;
			xfer->xferAsciiString(&key);
			xfer->xferUnsignedInt(&frame);
		}
	}

	UnsignedInt playedCount = static_cast<UnsignedInt>(s_playedEvents.size());
	xfer->xferUnsignedInt(&playedCount);
	if (loading)
	{
		for (UnsignedInt i = 0; i < playedCount; ++i)
		{
			AsciiString key;
			PlayedEvent played{};
			xfer->xferAsciiString(&key);
			xfer->xferUnsignedInt(&played.frame);
			xfer->xferCoord3D(&played.position);
			xfer->xferBool(&played.positioned);
			if (key.isNotEmpty())
				s_playedEvents[key] = played;
		}
	}
	else
	{
		for (const auto& entry : s_playedEvents)
		{
			AsciiString key = entry.first;
			PlayedEvent played = entry.second;
			xfer->xferAsciiString(&key);
			xfer->xferUnsignedInt(&played.frame);
			xfer->xferCoord3D(&played.position);
			xfer->xferBool(&played.positioned);
		}
	}

	UnsignedInt pendingCount = static_cast<UnsignedInt>(s_pending.size());
	xfer->xferUnsignedInt(&pendingCount);
	if (loading)
	{
		for (UnsignedInt i = 0; i < pendingCount; ++i)
		{
			AsciiString name;
			UnsignedInt frame = 0;
			Coord3D position{};
			Bool positioned = FALSE;
			xfer->xferAsciiString(&name);
			xfer->xferUnsignedInt(&frame);
			xfer->xferCoord3D(&position);
			xfer->xferBool(&positioned);
			if (const Event* event = findEvent(eventKey(name)))
				s_pending.push_back({event, name, frame, position, positioned});
		}
	}
	else
	{
		for (const Pending& pending : s_pending)
		{
			AsciiString name = pending.name;
			UnsignedInt frame = pending.frame;
			Coord3D position = pending.position;
			Bool positioned = pending.positioned;
			xfer->xferAsciiString(&name);
			xfer->xferUnsignedInt(&frame);
			xfer->xferCoord3D(&position);
			xfer->xferBool(&positioned);
		}
	}

	UnsignedInt rechargingCount = static_cast<UnsignedInt>(s_recharging.size());
	xfer->xferUnsignedInt(&rechargingCount);
	if (loading)
	{
		for (UnsignedInt i = 0; i < rechargingCount; ++i)
		{
			ObjectID objectID = INVALID_ID;
			AsciiString templateName;
			xfer->xferObjectID(&objectID);
			xfer->xferAsciiString(&templateName);
			const SpecialPowerTemplate* power = TheSpecialPowerStore
				? TheSpecialPowerStore->findSpecialPowerTemplate(templateName)
				: nullptr;
			if (objectID != INVALID_ID && power)
				s_recharging[{objectID, power->getID()}] = power;
		}
	}
	else
	{
		for (const auto& entry : s_recharging)
		{
			ObjectID objectID = entry.first.first;
			AsciiString templateName = entry.second ? entry.second->getName() : AsciiString::TheEmptyString;
			xfer->xferObjectID(&objectID);
			xfer->xferAsciiString(&templateName);
		}
	}

	transferObjectIDSet(xfer, s_seenRings);
	transferObjectIDSet(xfer, s_seenEnemies);
	transferObjectIDSet(xfer, s_rubbleMembers);
}

void resetDamageHistory()
{
	s_campDamage.clear();
	s_secondDamageDeadlines.clear();
}

void transferDamageHistory(Xfer* xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (loading)
		resetDamageHistory();

	UnsignedInt campCount = static_cast<UnsignedInt>(s_campDamage.size());
	xfer->xferUnsignedInt(&campCount);
	auto camp = s_campDamage.cbegin();
	for (UnsignedInt i = 0; i < campCount; ++i)
	{
		ObjectID castleID = loading ? INVALID_ID : camp->first;
		std::map<Int, UnsignedInt> attackers = loading ? std::map<Int, UnsignedInt>() : camp->second;
		xfer->xferObjectID(&castleID);
		UnsignedInt attackerCount = static_cast<UnsignedInt>(attackers.size());
		xfer->xferUnsignedInt(&attackerCount);
		auto attacker = attackers.cbegin();
		for (UnsignedInt j = 0; j < attackerCount; ++j)
		{
			Int playerIndex = loading ? 0 : attacker->first;
			UnsignedInt frame = loading ? 0 : attacker->second;
			xfer->xferInt(&playerIndex);
			xfer->xferUnsignedInt(&frame);
			if (loading)
				s_campDamage[castleID][playerIndex] = frame;
			else
				++attacker;
		}
		if (!loading)
			++camp;
	}

	UnsignedInt deadlineCount = static_cast<UnsignedInt>(s_secondDamageDeadlines.size());
	xfer->xferUnsignedInt(&deadlineCount);
	auto deadline = s_secondDamageDeadlines.cbegin();
	for (UnsignedInt i = 0; i < deadlineCount; ++i)
	{
		ObjectID objectID = loading ? INVALID_ID : deadline->first;
		UnsignedInt frame = loading ? 0 : deadline->second;
		xfer->xferObjectID(&objectID);
		xfer->xferUnsignedInt(&frame);
		if (loading)
			s_secondDamageDeadlines[objectID] = frame;
		else
			++deadline;
	}
}

void resetCooldownExtensions()
{
	s_cooldownExtensions.clear();
}

void transferCooldownExtensions(Xfer* xfer)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	if (loading)
		resetCooldownExtensions();

	UnsignedInt count = static_cast<UnsignedInt>(s_cooldownExtensions.size());
	xfer->xferUnsignedInt(&count);
	auto extension = s_cooldownExtensions.cbegin();
	for (UnsignedInt i = 0; i < count; ++i)
	{
		AsciiString key = loading ? AsciiString() : extension->first;
		UnsignedInt frame = loading ? 0 : extension->second;
		xfer->xferAsciiString(&key);
		xfer->xferUnsignedInt(&frame);
		if (loading)
			s_cooldownExtensions[key] = frame;
		else
			++extension;
	}
}

Bool isAuthoredEvent(const AsciiString& name)
{
	return name.isNotEmpty() && name.compareNoCase("None") != 0;
}

Bool isCoolingDownOrPending(const AsciiString& name, UnsignedInt frame)
{
	const AsciiString key = eventKey(name);
	const Event* event = findEvent(key);
	if (!event)
		return FALSE;
	return frame < cooldownEnd(key, *event) ||
		std::any_of(s_pending.begin(), s_pending.end(), [event](const Pending &pending) { return pending.event == event; });
}

#if !RTS_GENERALS
void extendSecondDamageDeadline(const Object& object, UnsignedInt frame)
{
	const UnsignedInt timeout = object.getTemplate()->getRotWKObjectData().evaEventSecondDamageFarFromFirstTimeout;
	if (!timeout)
		return;
	UnsignedInt& deadline = s_secondDamageDeadlines[object.getID()];
	deadline = std::max(deadline, frame + timeout);
}

void blockSecondDamageNearby(const Object& damaged, UnsignedInt frame)
{
	const auto& data = damaged.getTemplate()->getRotWKObjectData();
	if (data.evaEventSecondDamageFarFromFirstScanRange <= 0 || !isAuthoredEvent(data.evaEventDamagedOwner))
	{
		extendSecondDamageDeadline(damaged, frame);
		return;
	}
	ObjectIterator* nearby = ThePartitionManager->iterateObjectsInRange(damaged.getPosition(),
		data.evaEventSecondDamageFarFromFirstScanRange, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(nearby);
	for (const Object* object = nearby->first(); object; object = nearby->next())
	{
		if (object->getControllingPlayer() == damaged.getControllingPlayer() &&
			object->getTemplate()->getRotWKObjectData().evaEventDamagedOwner.compareNoCase(data.evaEventDamagedOwner) == 0)
			extendSecondDamageDeadline(*object, frame);
	}
}
#endif

Bool damagedByOtherThan(ObjectID castleID, Int playerIndex)
{
	const auto camp = s_campDamage.find(castleID);
	return camp != s_campDamage.end() && std::any_of(camp->second.begin(), camp->second.end(),
		[playerIndex](const auto& attacker) { return attacker.first != playerIndex; });
}

Bool damagedRecentlyBy(ObjectID castleID, Int playerIndex, UnsignedInt timeout)
{
	const auto camp = s_campDamage.find(castleID);
	if (camp == s_campDamage.end())
		return FALSE;
	const auto attacker = camp->second.find(playerIndex);
	return attacker != camp->second.end() && TheGameLogic->getFrame() <= attacker->second + timeout;
}

Bool isAnotherMemberRubble(const Object& member, ObjectID castleID)
{
	return std::any_of(s_rubbleMembers.begin(), s_rubbleMembers.end(), [&member, castleID](ObjectID id)
	{
		const Object* other = id == member.getID() ? nullptr : TheGameLogic->findObjectByID(id);
		const CastleMemberBehavior* otherMember = other ? CastleMemberBehavior::find(other) : nullptr;
		return otherMember && otherMember->getCastleID() == castleID;
	});
}
}

namespace RetailEva
{
void load()
{
	INI ini;
	ini.loadFileDirectory("Data\\INI\\Default\\Eva", INI_LOAD_OVERWRITE, nullptr, 0);
	ini.loadFileDirectory("Data\\INI\\Eva", INI_LOAD_OVERWRITE, nullptr, 0);
	s_scoredKills.clear();
	ini.loadFileDirectory("Data\\INI\\Default\\ScoredKillEvaAnnouncer", INI_LOAD_OVERWRITE, nullptr, 0);
	ini.loadFileDirectory("Data\\INI\\ScoredKillEvaAnnouncer", INI_LOAD_OVERWRITE, nullptr, 0);
	s_defaultScoredKills = s_scoredKills;
	s_defaultSettings = s_settings;
}

void parseEvent(INI *ini)
{
	static const FieldParse fields[] = {
		{ "Priority", INI::parseUnsignedInt, nullptr, offsetof(Event, priority) },
		{ "TimeBetweenEventsMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Event, repeat) },
		{ "TimeBetweenChecksMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Event, repeat) },
		{ "ExpirationTimeMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Event, expiration) },
		{ "MillisecondsToWaitBeforePlaying", INI::parseDurationUnsignedInt, nullptr, offsetof(Event, delay) },
		{ "QuietTimeMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Event, quiet) },
		{ "AlwaysPlayFromHomeBase", INI::parseBool, nullptr, offsetof(Event, fromBase) },
		{ "CountAsJumpToLocation", INI::parseBool, nullptr, offsetof(Event, jumpTo) },
		{ "OtherEvaEventsToBlock", INI::parseSoundsList, nullptr, offsetof(Event, blocks) },
		{ "SideSound", parseSideSound, nullptr, offsetof(Event, sides) },
		{ "SideSounds", parseSideSound, nullptr, offsetof(Event, sides) },
		{ nullptr, nullptr, nullptr, 0 }
	};

	const AsciiString name = ini->getNextToken();
	Event event = s_defaults ? s_defaults->effective() : Event{};
	ini->initFromINI(&event, fields);

	EventDefinition*& definition = name.compareNoCase("DefaultEvaEvent") == 0 ? s_defaults : s_events[eventKey(name)];
	const Bool isOverride = ini->getLoadType() == INI_LOAD_CREATE_OVERRIDES;
	EventDefinition* previous = definition ? static_cast<EventDefinition*>(definition->friend_getFinalOverride()) : nullptr;
	if (previous && !isOverride)
	{
		previous->data = std::move(event);
		return;
	}

	EventDefinition* next = newInstance(EventDefinition)(std::move(event));
	next->markAsOverride(isOverride);
	if (previous)
		previous->setNextOverride(next);
	else
		definition = next;
}

void parseSettings(INI *ini)
{
	static const FieldParse fields[] = {
		{ "EnemySightedMaxVoicePositionScanRange", INI::parseReal, nullptr, offsetof(Settings, sightRange) },
		{ "EnemyCampDestroyedDamageTimeoutMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Settings, enemyCampTimeout) },
		{ "FriendlyCampDestroyedDamageTimeoutMS", INI::parseDurationUnsignedInt, nullptr, offsetof(Settings, friendlyCampTimeout) },
		{ "MaxMillisecondsToKeepJumpToEvents", INI::parseUnsignedInt, nullptr, offsetof(Settings, jumpKeep) },
		{ "MaxMillisecondsBeforeResettingLastJumpTo", INI::parseUnsignedInt, nullptr, offsetof(Settings, jumpReset) },
		{ "MinDistanceBetweenJumpToEvents", INI::parseReal, nullptr, offsetof(Settings, jumpDistance) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	ini->initFromINI(&s_settings, fields);
}

void reset()
{
	resetPlayback();
	resetDamageHistory();
	s_scoredKills = s_defaultScoredKills;
	s_settings = s_defaultSettings;
	if (s_defaults)
		s_defaults = static_cast<EventDefinition*>(s_defaults->deleteOverrides());
	for (auto it = s_events.begin(); it != s_events.end();)
	{
		if (it->second && it->second->deleteOverrides())
			++it;
		else
			it = s_events.erase(it);
	}
}

void unload()
{
	resetPlayback();
	resetDamageHistory();
	s_settings = s_defaultSettings = Settings{};
	deleteInstance(s_defaults);
	s_defaults = nullptr;
	for (const auto& entry : s_events)
		deleteInstance(entry.second);
	s_events.clear();
}

void parseScoredKillAnnouncer(INI* ini)
{
	static const FieldParse fields[] = {
		{ "EvaEvent", INI::parseAsciiString, nullptr, offsetof(ScoredKillAnnouncer, event) },
		{ "CountOnlyKillsByLocalPlayer", INI::parseBool, nullptr, offsetof(ScoredKillAnnouncer, byLocal) },
		{ "CountOnlyKillsAgainstLocalPlayer", INI::parseBool, nullptr, offsetof(ScoredKillAnnouncer, againstLocal) },
		{ "MinimumCountForAnnouncement", INI::parseUnsignedInt, nullptr, offsetof(ScoredKillAnnouncer, minimumCount) },
		{ "MaximumTimeForAnnouncementMS", INI::parseDurationUnsignedInt, nullptr, offsetof(ScoredKillAnnouncer, maximumAge) },
		{ "ObjectFilter", SpecialPowerObjectFilter::parse, nullptr, offsetof(ScoredKillAnnouncer, filter) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	const AsciiString name = ini->getNextToken();
	auto rule = std::find_if(s_scoredKills.begin(), s_scoredKills.end(),
		[&name](const ScoredKillAnnouncer& other) { return other.name.compareNoCase(name) == 0; });
	if (rule == s_scoredKills.end())
	{
		s_scoredKills.emplace_back();
		rule = s_scoredKills.end() - 1;
		rule->name = name;
	}
	ini->initFromINI(&*rule, fields);
}

void scoredKill(const Object& killer, const Object& victim)
{
	const Player* local = ThePlayerList->getLocalPlayer();
	const Player* owner = killer.getControllingPlayer();
	if (!local || !owner || !TheGameLogic->isScoringEnabled() || killer.getRelationship(&victim) != ENEMIES ||
		victim.testStatus(OBJECT_STATUS_UNDER_CONSTRUCTION) || victim.isKindOf(KINDOF_CLICK_THROUGH))
		return;

	const Int index = owner->getPlayerIndex();
	if (index < 0 || index >= MAX_PLAYER_COUNT)
		return;
	const UnsignedInt now = TheGameLogic->getFrame();
	for (auto& rule : s_scoredKills)
	{
		if (!rule.minimumCount || (rule.byLocal && owner != local) ||
			(rule.againstLocal && victim.getControllingPlayer() != local) ||
			!rule.filter.matchesObject(&killer, &victim))
			continue;
		auto& window = rule.kills[index];
		window.expire(now, rule.maximumAge);
		if (window.frames.size() >= rule.minimumCount)
			window.frames.pop_front();
		window.frames.push_back(now);
		window.position = *victim.getPosition();
	}
}

void xfer(Xfer* xfer, Bool present)
{
	const Bool loading = xfer->getXferMode() == XFER_LOAD;
	RetailSaveBlocks::transferSection<Xfer>(xfer, loading, present, {
		{"scored-kill-announce", [loading](Xfer* x) {
			if (loading)
				resetScoredKills();
			UnsignedInt count = static_cast<UnsignedInt>(s_scoredKills.size());
			x->xferUnsignedInt(&count);
			for (UnsignedInt i = 0; i < count; ++i)
			{
				AsciiString name = loading ? AsciiString() : s_scoredKills[i].name;
				x->xferAsciiString(&name);
				const Int size = x->beginBlock();
				auto rule = loading ? std::find_if(s_scoredKills.begin(), s_scoredKills.end(),
					[&name](const ScoredKillAnnouncer& other) { return other.name.compareNoCase(name) == 0; }) :
					s_scoredKills.begin() + i;
				if (rule == s_scoredKills.end())
					x->skip(size);
				else
					transferScoredKillRule(x, *rule);
				x->endBlock();
			}
		}, resetScoredKills},
		{"eva-state", transferRuntimeState, resetRuntimeState},
		{"eva-damage-history", transferDamageHistory, resetDamageHistory},
		{"eva-cooldown-extensions", transferCooldownExtensions, resetCooldownExtensions}
	});
}

void playRecorded(const RetailEvaEvent& record)
{
	if (!RetailFileLayers::enabled() || !ThePlayerList || !TheGameLogic)
		return;
	if (record.recipientPlayerIndex < 0 || record.recipientPlayerIndex >= ThePlayerList->getPlayerCount())
		return;
	const Player* recipient = ThePlayerList->getNthPlayer(record.recipientPlayerIndex);
	if (!recipient || recipient != rts::getObservedOrLocalPlayer_Safe())
		return;

	const auto frame = TheGameLogic->getFrame();
	AsciiString name = record.name;
	if (record.secondDamageFallback.isNotEmpty() && isCoolingDownOrPending(name, frame))
		name = record.secondDamageFallback;

	const auto key = eventKey(name);
	const Event* event = findEvent(key);
	const Coord3D* position = record.position ? &*record.position : nullptr;
	const Coord3D* location = record.radarPosition ? &*record.radarPosition : position;
	if (location && TheRadar && record.ping != Ping::None)
	{
		const Bool jumpTo = record.ping == Ping::Attack || !event || event->jumpTo;
		const RadarEventType type = radarType(record.ping);
		if (record.ping == Ping::Generic || record.ping == Ping::Upgrade)
			TheRadar->createEvent(location, type, 4.0f, jumpTo);
		else if (record.ping == Ping::JumpOnly)
		{
			if (event && jumpTo)
				TheRadar->tryEvent(type, location);
		}
		else if (record.ping == Ping::Attack || event || name.isEmpty())
			TheRadar->tryEvent(type, location, jumpTo);
	}
	if (!event)
		return;

	const UnsignedInt end = cooldownEnd(key, *event);
	if (frame < end)
	{
		if (frame + event->quiet > end)
			s_cooldownExtensions[key] = frame + event->quiet;
		return;
	}
	if (std::any_of(s_pending.begin(), s_pending.end(), [event](const Pending &pending) { return pending.event == event; }))
		return;
	s_pending.push_back({event, name, frame, position ? *position : Coord3D{}, position != nullptr});
}

void queue(const Player *recipient, const AsciiString &name, const Coord3D *position, Ping ping,
	const Coord3D *radarPosition)
{
	if (!RetailFileLayers::enabled() || !recipient || !ThePlayerList || !TheGameLogic)
		return;
	RetailEvaEvent record;
	record.recipientPlayerIndex = recipient->getPlayerIndex();
	record.name = name;
	if (position)
		record.position = *position;
	record.ping = ping;
	if (radarPosition)
		record.radarPosition = *radarPosition;
	TheGameLogic->playRetailEva(record);
}

Bool getLastPlayed(const AsciiString &name, UnsignedInt &frame, Coord3D *position)
{
	const auto found = s_playedEvents.find(eventKey(name));
	if (found == s_playedEvents.end() || (position && !found->second.positioned))
		return FALSE;
	frame = found->second.frame;
	if (position)
		*position = found->second.position;
	return TRUE;
}

void markFirstSighted(const Object& object)
{
#if !RTS_GENERALS
	const Object* control = SlavedUpdate::getEvaSightedControl(&object);
#else
	const Object* control = &object;
#endif
	s_seenEnemies.insert(control->getID());
}

void watchRecharge(const Object &object, const SpecialPowerTemplate &power)
{
	if (RetailFileLayers::enabled() && object.getControllingPlayer() == rts::getObservedOrLocalPlayer_Safe())
		s_recharging[{object.getID(), power.getID()}] = &power;
}

static void updateWorldEvents(Player &player, UnsignedInt frame)
{
	for (auto it = s_recharging.begin(); it != s_recharging.end(); )
	{
		Object *object = TheGameLogic->findObjectByID(it->first.first);
		const SpecialPowerModuleInterface *module = object ? object->getSpecialPowerModule(it->second) : nullptr;
		if (!module || object->isEffectivelyDead() || object->getControllingPlayer() != &player)
			it = s_recharging.erase(it);
		else if (module->getReadyFrame() <= frame && module->isReady())
		{
			queue(&player, it->second->getName(), object->getPosition(), Ping::JumpOnly);
			it = s_recharging.erase(it);
		}
		else
			++it;
	}

	if (frame % LOGICFRAMES_PER_SECOND != 0)
		return;
	for (const Object *object = TheGameLogic->getFirstObject(); object; object = object->getNextObject())
	{
		if (object->isKindOf(KINDOF_ONE_RING) && !object->isEffectivelyDead() &&
			object->getShroudedStatus(player.getPlayerIndex()) <= OBJECTSHROUD_PARTIAL_CLEAR &&
			s_seenRings.insert(object->getID()).second)
			queue(&player, "DiscoveredRing", object->getPosition(), Ping::OneRing);
#if !RTS_GENERALS
		if (!RetailFileLayers::enabled() || object->isEffectivelyDead() || object->getEnclosingContainedBy() ||
			(object->testStatus(OBJECT_STATUS_STEALTHED) && !object->testStatus(OBJECT_STATUS_DETECTED)))
			continue;
		const Object* control = SlavedUpdate::getEvaSightedControl(object);
		const AsciiString& event = control->getTemplate()->getRotWKObjectData().evaEnemyObjectSightedEvent;
		if (!event.isEmpty() && event.compareNoCase("None") != 0 &&
			player.getRelationship(control->getTeam()) == ENEMIES &&
			ThePartitionManager->getShroudStatusForPlayer(player.getPlayerIndex(), object->getPosition()) == CELLSHROUD_CLEAR &&
			s_seenEnemies.insert(control->getID()).second)
			queue(&player, event, control->getPosition(), Ping::JumpOnly);
#endif
	}
}

void update()
{
	if (!TheGameLogic || !ThePlayerList || !TheAudio)
		return;

	Player *player = rts::getObservedOrLocalPlayer_Safe();
	if (!player || !TheGameLogic->isInGame())
		return;
	if (s_viewer && s_viewer != player)
		resetPlayback();
	s_viewer = player;

	const auto frame = TheGameLogic->getFrame();
	if (player == ThePlayerList->getLocalPlayer())
		updateScoredKills(*player, frame);
	updateWorldEvents(*player, frame);
	std::erase_if(s_pending, [frame](const Pending &pending)
	{
		return frame - pending.frame > std::max(pending.event->delay, pending.event->expiration);
	});
	if (s_pending.empty() || frame < s_quietUntil || s_speech.isCurrentlyPlaying())
		return;

	auto selected = s_pending.end();
	for (auto it = s_pending.begin(); it != s_pending.end(); ++it)
	{
		if (frame - it->frame >= it->event->delay &&
			(selected == s_pending.end() || it->event->priority > selected->event->priority))
			selected = it;
	}
	if (selected == s_pending.end())
		return;

	const Pending pending = *selected;
	s_pending.erase(selected);
	const Event &event = *pending.event;

	markPlayed(eventKey(pending.name), frame);
	s_quietUntil = frame + event.quiet;
	for (const AsciiString &name : event.blocks)
	{
		const auto key = eventKey(name);
		const Event* blocked = findEvent(key);
		if (!blocked)
			continue;
		markPlayed(key, frame);
		std::erase_if(s_pending, [blocked](const Pending &other) { return other.event == blocked; });
	}

	Coord3D position = pending.position;
	const Bool positioned = event.fromBase ? player->getAiBaseCenter(&position) : pending.positioned;
	s_playedEvents.insert_or_assign(eventKey(pending.name), PlayedEvent{frame, position, positioned});

	const SideSound *side = findSound(event, *player);
	if (!side || side->sounds.empty())
		return;
	const Int last = static_cast<Int>(side->sounds.size() - 1);
	const AsciiString &sound = side->sounds[FixedClock::isEnabled() ? GameAudioRandomValue(0, last) : GameClientRandomValue(0, last)];
	if (sound.compareNoCase("None") == 0)
		return;

	AudioEventRTS speech(sound);
	speech.setPlayerIndex(player->getPlayerIndex());
	if (positioned)
		speech.setPosition(&position);
	const Bool valid = TheAudio->isValidAudioEvent(&speech);
	if (valid)
	{
		s_speech = speech;
		s_speech.setPlayingHandle(TheAudio->addAudioEvent(&s_speech));
	}
	if (std::getenv("GENERALSX_RETAIL_EVA_LOG"))
	{
		std::fprintf(stderr, "EVA frame=%u event=%s sound=%s valid=%d\n", frame, pending.name.str(), sound.str(), valid);
		std::fflush(stderr);
	}
}

#if !RTS_GENERALS
void underAttack(Object &object, const DamageInfo &damage)
{
	const Player *owner = object.getControllingPlayer();
	const Player *viewer = rts::getObservedOrLocalPlayer_Safe();
	if (!owner || !viewer || !TheGameLogic)
		return;

	if (owner != viewer)
		return;

	const auto &events = object.getTemplate()->getRotWKObjectData();
	const Object *source = TheGameLogic->findObjectByID(damage.in.m_sourceID);
	const Object *horde = HordeContain::getAnchor(&object);
	const auto combat = MAKE_MODELCONDITION_MASK2(MODELCONDITION_EMOTION_ALERT, MODELCONDITION_ATTACKING);
	const Bool canBeAmbushed = events.evaEventAmbushed.isNotEmpty() &&
		!object.getLogicModelConditions().test(MODELCONDITION_ENGAGED) &&
		!object.getLogicModelConditions().testForAny(combat) &&
		(!horde || !horde->getLogicModelConditions().testForAny(combat));

	const AsciiString *name = &events.evaEventDamagedOwner;
	if (canBeAmbushed && source && object.getRelationship(source) == ENEMIES && !source->isLogicallyVisible())
		name = &events.evaEventAmbushed;
	else if (damage.in.m_damageType == DAMAGE_LOGICAL_FIRE)
	{
		if (events.evaEventDamagedByFireOwner.isNotEmpty())
			name = &events.evaEventDamagedByFireOwner;
	}
	else if (events.evaEventDamagedFromShroudedSourceOwner.isNotEmpty() && source && source->getDrawable() &&
		source->getDrawable()->getFullyObscuredByShroud())
		name = &events.evaEventDamagedFromShroudedSourceOwner;

	const Bool substitutable = name != &events.evaEventDamagedByFireOwner;

	AsciiString selected = name->isEmpty()
		? AsciiString(object.isKindOf(KINDOF_STRUCTURE) ? "StructureUnderAttack" : "UnitUnderAttack")
		: *name;
	if (selected.compareNoCase("None") == 0)
		return;

	const UnsignedInt frame = TheGameLogic->getFrame();
	const auto deadline = s_secondDamageDeadlines.find(object.getID());
	RetailEvaEvent record;
	record.recipientPlayerIndex = owner->getPlayerIndex();
	record.name = selected;
	if (substitutable && isAuthoredEvent(events.evaEventSecondDamageFarFromFirstOwner) &&
		(deadline == s_secondDamageDeadlines.end() || deadline->second <= frame))
		record.secondDamageFallback = events.evaEventSecondDamageFarFromFirstOwner;
	if (const Coord3D* pos = object.getPosition())
		record.position = *pos;
	record.ping = object.friend_getRadarData() ? Ping::Attack : Ping::None;
	TheGameLogic->playRetailEva(record);
	blockSecondDamageNearby(object, frame);
}
#endif

void destroyed(const Object &object)
{
	Player *owner = object.getControllingPlayer();
	Player *viewer = rts::getObservedOrLocalPlayer_Safe();
	if (!owner || !viewer)
		return;

	const auto &data = object.getTemplate()->getRotWKObjectData();
	if (owner == viewer)
		queue(viewer, data.evaEventDieOwner, object.getPosition(), Ping::JumpOnly);
	else
	{
		const Relationship relationship = viewer->getRelationship(object.getTeam());
		const Int playerIndex = viewer->getPlayerIndex();
		if (object.getShroudedStatus(playerIndex) > OBJECTSHROUD_PARTIAL_CLEAR ||
			ThePartitionManager->getShroudStatusForPlayer(playerIndex, object.getPosition()) != CELLSHROUD_CLEAR ||
			(relationship == ENEMIES && object.testStatus(OBJECT_STATUS_STEALTHED) &&
			 !object.testStatus(OBJECT_STATUS_DETECTED) && !object.testStatus(OBJECT_STATUS_DISGUISED)))
			return;

		if (relationship == ALLIES)
			queue(viewer, data.evaEventDieAlly, object.getPosition(), Ping::JumpOnly);
		else if (relationship == ENEMIES)
			queue(viewer, data.evaEventDieEnemy, object.getPosition(), Ping::JumpOnly);
	}
}

void damaged(const Object& object, const DamageInfo& damage)
{
	const CastleMemberBehavior* member = CastleMemberBehavior::find(&object);
	if (!member || !CastleBehavior::find(TheGameLogic->findObjectByID(member->getCastleID())))
		return;
	for (Int playerIndex = 0; playerIndex < MAX_PLAYER_COUNT; ++playerIndex)
	{
		if (damage.in.m_sourcePlayerMask & (1 << playerIndex))
			s_campDamage[member->getCastleID()][playerIndex] = TheGameLogic->getFrame();
	}
}

void bodyDamageStateChanged(const Object& object, BodyDamageType state)
{
	if (state < BODY_REALLYDAMAGED)
	{
		s_rubbleMembers.erase(object.getID());
		return;
	}
	const CastleMemberBehavior* member = state == BODY_RUBBLE ? CastleMemberBehavior::find(&object) : nullptr;
	if (!member || !member->countsForEvaCastleBreached())
		return;
	const Player* viewer = rts::getObservedOrLocalPlayer_Safe();
	if (viewer && object.getControllingPlayer() == viewer &&
		CastleBehavior::find(TheGameLogic->findObjectByID(member->getCastleID())) &&
		!isAnotherMemberRubble(object, member->getCastleID()))
		queue(viewer, "CastleBreached", object.getPosition(), Ping::JumpOnly);
	s_rubbleMembers.insert(object.getID());
}

void castleUnpacked(const Object& castle)
{
	s_campDamage.erase(castle.getID());
}

void castleDestroyed(const Object &castle, const Object *keep)
{
	const Player *owner = castle.getControllingPlayer();
	const Player *viewer = rts::getObservedOrLocalPlayer_Safe();
	if (owner && viewer)
	{
		const CastleMemberBehavior *member = keep ? CastleMemberBehavior::find(keep) : nullptr;
		const auto choose = [member](const AsciiString& (CastleMemberBehavior::*authored)() const, const char* fallback)
		{
			return member && (member->*authored)().isNotEmpty() ? (member->*authored)() : AsciiString(fallback);
		};
		const Relationship relationship = viewer->getRelationship(owner->getDefaultTeam());
		AsciiString eventName;
		if (owner == viewer || relationship == ALLIES)
		{
			if (damagedByOtherThan(castle.getID(), owner->getPlayerIndex()))
				eventName = owner == viewer
					? choose(&CastleMemberBehavior::getCampDestroyedOwnerEvaEvent, "CampDestroyed")
					: choose(&CastleMemberBehavior::getCampDestroyedAllyEvaEvent, "AllyCampDestroyed");
		}
		else if (relationship == ENEMIES &&
			damagedRecentlyBy(castle.getID(), viewer->getPlayerIndex(), s_settings.enemyCampTimeout))
			eventName = choose(&CastleMemberBehavior::getCampDestroyedAttackerEvaEvent, "EnemyCampDestroyed");
		if (isAuthoredEvent(eventName))
			queue(viewer, eventName, keep ? keep->getPosition() : castle.getPosition(), Ping::JumpOnly);
	}
	s_campDamage.erase(castle.getID());
}
}
