#include "PreRTS.h"

#include "GameLogic/RetailTestSwitches.h"

#include "Common/AudioEventRTS.h"
#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RetailINIStartup.h"
#include "Common/ThingTemplate.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/LogicRngTrace.h"
#include "GameLogic/Object.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#if defined(__APPLE__) || defined(__linux__)
#include <dlfcn.h>
#endif
#include <vector>

namespace
{
Bool testing()
{
	static const Bool active = std::getenv("GENERALSX_TEST_COMMANDS") && *std::getenv("GENERALSX_TEST_COMMANDS");
	return active;
}

class TestSwitch
{
public:
	explicit TestSwitch(const char* name)
	{
		const char* value = testing() ? std::getenv(name) : nullptr;
		if (value)
			m_value = value;
	}

	const char* get() const { return m_value.empty() ? nullptr : m_value.c_str(); }

private:
	std::string m_value;
};

UnsignedInt rngTraceEnd()
{
	static const UnsignedInt end = [] {
		const TestSwitch setting("GENERALSX_TEST_LOGIC_RNG_BEFORE");
		if (!setting.get())
			return 0u;
		const std::string_view value(setting.get());
		UnsignedInt frame = 0;
		const auto result = std::from_chars(value.data(), value.data() + value.size(), frame);
		return result.ec == std::errc{} && result.ptr == value.data() + value.size() ? frame : 0u;
	}();
	return end;
}

bool rngTraceActive()
{
	const UnsignedInt end = rngTraceEnd();
	return end != 0 && TheGameLogic && TheGameLogic->getFrame() < end;
}

thread_local LogicRngTrace::Context rngTraceContext;

std::vector<std::string> split(const std::string& text, char separator)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (start <= text.size())
	{
		size_t end = text.find(separator, start);
		if (end == std::string::npos)
			end = text.size();
		if (end > start)
			parts.push_back(text.substr(start, end - start));
		start = end + 1;
	}
	return parts;
}

Int findFaction(const std::string& name)
{
	Int firstPlayable = PLAYERTEMPLATE_RANDOM;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate* faction = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (!faction->isPlayableSide())
			continue;
		if (faction->getName() == name.c_str())
			return i;
		if (firstPlayable == PLAYERTEMPLATE_RANDOM)
			firstPlayable = i;
	}
	return firstPlayable;
}

Bool frameListed(const std::string& ranges, UnsignedInt frame)
{
	for (const std::string& range : split(ranges, ','))
	{
		const size_t dash = range.find('-');
		const UnsignedInt first = std::strtoul(range.c_str(), nullptr, 10);
		const UnsignedInt last = dash == std::string::npos ? first : std::strtoul(range.c_str() + dash + 1, nullptr, 10);
		if (frame >= first && frame <= last)
			return TRUE;
	}
	return FALSE;
}

Bool traceLabel(const char* value, std::string& label)
{
	if (!value || !TheGameLogic)
		return FALSE;
	const std::string spec = split(value, ';').front();
	const size_t colon = spec.find(':');
	if (colon == std::string::npos || !frameListed(spec.substr(colon + 1), TheGameLogic->getFrame()))
		return FALSE;
	label = spec.substr(0, colon);
	return TRUE;
}

Bool s_replayCleared = FALSE;
Bool s_measuringWalls = FALSE;
Int s_wallRebuilds = 0;
Bool s_setupApplied = FALSE;
Bool s_hasSceneSetup = FALSE;
std::string s_sceneSetup;
UnsignedInt s_sceneMaxBuildFrames = 0;
Bool s_hasBaseGame = FALSE;
std::array<GameSlot, MAX_SLOTS> s_baseSlots;
UnsignedInt s_baseLocalIP = 0;
Bool s_mapIniParticlesLoaded = FALSE;
Bool s_skirmishExited = FALSE;
Bool s_returnMenuEscaped = FALSE;
thread_local UnsignedInt s_rngPreviousFrame = 0;
thread_local unsigned s_rngOrdinal = 0;

[[noreturn]] void rejectTestStart(Int slot, const char* reason)
{
	std::fprintf(stderr, "TEST setup: slot%d.start %s\n", slot, reason);
	std::exit(EXIT_FAILURE);
}
}

LogicRngTrace::Scope::Scope(const Object* object, const char* phase, bool includeContainer)
	: m_active(rngTraceActive())
{
	if (!m_active)
		return;
	m_previous = rngTraceContext;
	const Object* parent = object && includeContainer ? object->getContainedBy() : nullptr;
	const ThingTemplate* type = object ? object->getTemplate() : nullptr;
	rngTraceContext = {
		object ? static_cast<unsigned>(object->getID()) : 0,
		parent ? static_cast<unsigned>(parent->getID()) : 0,
		type ? type->getName().str() : "-",
		phase
	};
}

LogicRngTrace::Scope::~Scope()
{
	if (m_active)
		rngTraceContext = m_previous;
}

void LogicRngTrace::record(const char* type, const char* file, int line, double minimum, double maximum,
	double result, UnsignedInt raw, bool advancesLogicRng, const void* returnAddress)
{
	if (!rngTraceActive())
		return;
	const auto frame = TheGameLogic->getFrame();
	if (frame != s_rngPreviousFrame)
	{
		s_rngPreviousFrame = frame;
		s_rngOrdinal = 0;
	}

	const char* caller = "-";
#if defined(__APPLE__) || defined(__linux__)
	Dl_info info{};
	if (returnAddress && dladdr(returnAddress, &info) && info.dli_sname)
		caller = info.dli_sname;
#else
	(void)returnAddress;
#endif
	const auto& context = rngTraceContext;
	std::fprintf(stderr, "LOGIC_RNG\t%u\t%u\t%s\t%s\t%d\t%s\t%u\t%s\t%u\t%s\t%a\t%a\t%a\t%08X\t%d\n",
		frame, ++s_rngOrdinal, type, file ? file : "-", line, caller, context.objectId, context.templateName,
		context.parentId, context.phase, minimum, maximum, result, raw, advancesLogicRng ? 1 : 0);
}

void RetailTestSwitches::setupGame(GameInfo& game)
{
	if (!testing())
		return;
	if (s_setupApplied)
		return;
	if (RetailTestCommands::scenesActive() && !s_hasBaseGame)
	{
		for (Int i = 0; i < MAX_SLOTS; ++i)
		{
			if (const GameSlot* slot = game.getSlot(i))
				s_baseSlots[i] = *slot;
		}
		s_baseLocalIP = game.getLocalIP();
		s_hasBaseGame = TRUE;
	}
	const char* value = nullptr;
	if (s_hasSceneSetup)
	{
		value = s_sceneSetup.empty() ? nullptr : s_sceneSetup.c_str();
	}
	else if (RetailTestCommands::scenesActive())
	{
		game.setSeed(RetailTestCommands::initialSceneSeed());
		const char* sceneSetup = RetailTestCommands::initialSceneSetup();
		value = (sceneSetup && *sceneSetup) ? sceneSetup : nullptr;
	}
	else
	{
		static const TestSwitch setting("GENERALSX_TEST_SETUP");
		value = setting.get();
	}
	if (!value)
		return;
	s_setupApplied = TRUE;
	std::array<std::optional<Int>, MAX_SLOTS> starts{};
	bool hasExplicitStart = false;
	for (const std::string& entry : split(value, ';'))
	{
		const size_t equals = entry.find('=');
		if (equals == std::string::npos)
			continue;
		const std::string key = entry.substr(0, equals);
		const std::string setting = entry.substr(equals + 1);
		if (key == "say")
		{
			std::fprintf(stderr, "TEST %s\n", setting.c_str());
		}
		else if (key == "cash")
		{
			Money cash = game.getStartingCash();
			cash.init();
			cash.setStartingCash(std::atoi(setting.c_str()));
			game.setStartingCash(cash);
		}
		else if (key == "local")
		{
			game.setLocalIP(game.getSlot(std::atoi(setting.c_str()))->getIP());
		}
		else if (key.starts_with("slot") && key.ends_with(".start"))
		{
			const char* indexEnd = key.data() + key.size() - std::string_view(".start").size();
			Int index = -1;
			const auto parsedIndex = std::from_chars(key.data() + 4, indexEnd, index);
			Int start = -1;
			const auto end = setting.data() + setting.size();
			const auto parsedStart = std::from_chars(setting.data(), end, start);
			if (parsedIndex.ec != std::errc{} || parsedIndex.ptr != indexEnd || index < 0 || index >= MAX_SLOTS ||
				parsedStart.ec != std::errc{} || parsedStart.ptr != end || start < 0 || start >= MAX_SLOTS)
				rejectTestStart(index, "out of range");
			if (starts[index])
				rejectTestStart(index, "specified twice");
			starts[index] = start;
			hasExplicitStart = true;
		}
		else if (key.size() > 6 && key.compare(0, 4, "slot") == 0 && key[5] == '.')
		{
			GameSlot* slot = game.getSlot(key[4] - '0');
			const std::string field = key.substr(6);
			if (field == "state")
				slot->m_state = setting == "closed" ? SLOT_CLOSED : setting == "player" ? SLOT_PLAYER :
					setting == "easy" ? SLOT_EASY_AI : SLOT_RETAIL_BRUTAL_AI;
			else if (field == "ip")
				slot->m_IP = std::atoi(setting.c_str());
			else if (field == "faction")
				slot->m_playerTemplate = findFaction(setting);
			else if (field == "template")
				slot->m_playerTemplate = std::atoi(setting.c_str());
			else if (field == "original-template")
				slot->m_origPlayerTemplate = std::atoi(setting.c_str());
		}
	}
	if (!hasExplicitStart)
		return;

	const MapMetaData* map = TheMapCache ? TheMapCache->findMap(game.getMap()) : nullptr;
	std::array<bool, MAX_SLOTS> occupiedStarts{};
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		GameSlot* slot = game.getSlot(i);
		if (!slot || !slot->isOccupied())
		{
			if (starts[i])
				rejectTestStart(i, "requires an occupied slot");
			continue;
		}
		const Int start = starts[i].value_or(slot->getStartPos());
		if (start < 0)
			continue;
		if (!map || start >= map->m_numPlayers || start >= MAX_SLOTS)
			rejectTestStart(i, "out of range");
		if (occupiedStarts[start])
			rejectTestStart(i, "duplicates a map start");
		occupiedStarts[start] = true;
		if (starts[i])
			slot->setStartPos(start);
	}
}

Bool RetailTestSwitches::suppressStartObjects()
{
	static const TestSwitch setting("GENERALSX_TEST_NO_START_OBJECTS");
	return setting.get() != nullptr;
}

Bool RetailTestSwitches::suppressEndGameTimer(UnsignedInt frame)
{
	if (!testing())
		return FALSE;
	static const TestSwitch setting("GENERALSX_TEST_END_GAME_TIMER");
	const char* value = setting.get();
	if (!value)
		return FALSE;
	for (const std::string& message : split(value, ';'))
		if (message != "quiet")
			std::fprintf(stderr, "TEST %s at frame=%u\n", message.c_str(), frame);
	return TRUE;
}

Bool RetailTestSwitches::suppressVictory()
{
	if (!testing())
		return FALSE;
	static const TestSwitch setting("GENERALSX_TEST_NO_VICTORY");
	return setting.get() != nullptr;
}

void RetailTestSwitches::linkWaypointPath(TerrainLogic& terrain)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_WAYPOINT_PATH");
	const char* value = setting.get();
	if (!value)
		return;
	const std::vector<std::string> path = split(split(value, ';').front(), '|');
	if (path.size() != 3)
		return;
	Waypoint* start = nullptr;
	Waypoint* end = nullptr;
	for (Waypoint* point = terrain.getFirstWaypoint(); point; point = point->getNext())
	{
		if (point->getName() == path[0].c_str())
			start = point;
		if (point->getName() == path[1].c_str())
			end = point;
	}
	if (!start || !end || start->m_numLinks != 0)
		return;
	start->m_pathLabel1.set(path[2].c_str());
	end->m_pathLabel1.set(path[2].c_str());
	start->m_links[0] = end;
	start->m_numLinks = 1;
}

void RetailTestSwitches::traceUnderAttack(const Object& victim, const DamageInfo& damage)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_TRACE_UNDER_ATTACK");
	if (setting.get())
		std::fprintf(stderr, "TEST own-attack-event victim=%u source=%u\n",
			static_cast<UnsignedInt>(victim.getID()), static_cast<UnsignedInt>(damage.in.m_sourceID));
}

void RetailTestSwitches::traceFXObject(const void* list, const Object* primary)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_TRACE_FX_OBJECT");
	std::string label;
	if (primary && traceLabel(setting.get(), label))
		std::fprintf(stderr, "TEST %s fx-object frame=%u address=%p id=%u\n", label.c_str(),
			TheGameLogic->getFrame(), list, static_cast<UnsignedInt>(primary->getID()));
}

void RetailTestSwitches::traceFXPosition(const void* list, const Coord3D* primary)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_TRACE_FX_POSITION");
	std::string label;
	if (primary && traceLabel(setting.get(), label))
		std::fprintf(stderr, "TEST %s fx-position frame=%u address=%p x=%.1f y=%.1f\n", label.c_str(),
			TheGameLogic->getFrame(), list, primary->x, primary->y);
}

void RetailTestSwitches::traceAudioEvent(const AudioEventRTS& event)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_TRACE_AUDIO_EVENTS");
	if (setting.get())
		std::fprintf(stderr, "TEST audio-event frame=%u name=%s object=%u\n",
			TheGameLogic ? TheGameLogic->getFrame() : 0u,
			event.getEventName().str(),
			static_cast<UnsignedInt>(const_cast<AudioEventRTS&>(event).getObjectID()));
}

UnsignedByte RetailTestSwitches::logicSaveVersion(UnsignedByte version)
{
	if (!testing())
		return version;
	static const TestSwitch setting("GENERALSX_TEST_LOGIC_SAVE_VERSION");
	const char* value = setting.get();
	if (!value)
		return version;
	const UnsignedByte legacy = static_cast<UnsignedByte>(std::atoi(value));
	std::fprintf(stderr, "TEST castle-area-backfill legacy logic version=%u\n", legacy);
	return legacy;
}

UnsignedByte RetailTestSwitches::gameStateSaveVersion(UnsignedByte version)
{
	static const TestSwitch setting("GENERALSX_TEST_GAME_STATE_SAVE_VERSION");
	const char* value = setting.get();
	return value ? static_cast<UnsignedByte>(std::atoi(value)) : version;
}

Int RetailTestSwitches::replayLogicRate(Int rate)
{
	static const TestSwitch setting("GENERALSX_TEST_REPLAY_LOGIC_RATE");
	const char* value = setting.get();
	return value ? std::atoi(value) : rate;
}

void RetailTestSwitches::loadMapINIParticles()
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_MAP_INI_PARTICLES");
	if (s_mapIniParticlesLoaded || !setting.get())
		return;
	s_mapIniParticlesLoaded = TRUE;
	const Int initialized = RetailINIStartup::loadSubsystem("TheFXParticleSystemManager");
	std::fprintf(stderr, "TEST map-ini retail particle definitions initialized=%d\n", initialized);
}

void RetailTestSwitches::frameStart(UnsignedInt frame)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_ALLOW_BUILD");
	const char* value = setting.get();
	if (!value)
		return;
	const std::string spec = split(value, ';').front();
	const size_t colon = spec.find(':');
	if (colon == std::string::npos || std::strtoul(spec.c_str(), nullptr, 10) != frame)
		return;
	Player* player = ThePlayerList->findPlayerWithNameKey(TheNameKeyGenerator->nameToKey(spec.c_str() + colon + 1));
	if (player)
		player->setCanBuildUnits(TRUE);
}

void RetailTestSwitches::exitSkirmish(UnsignedInt frame)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_EXIT_SKIRMISH_AT");
	const char* value = setting.get();
	if (s_skirmishExited || !value || std::strtoul(value, nullptr, 10) != frame || TheGameLogic->getGameMode() != GAME_SKIRMISH)
		return;
	s_skirmishExited = TRUE;
	TheGameLogic->exitGame();
}

void RetailTestSwitches::replayCleared(UnsignedInt frame)
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_ESCAPE_REPLAY_MENU");
	if (!setting.get() || TheGameLogic->getGameMode() != GAME_REPLAY)
		return;
	std::fprintf(stderr, "TEST followup replay cleared at frame %u\n", frame);
	s_replayCleared = TRUE;
}

void RetailTestSwitches::returnMenuDrawn(GameWindow* window)
{
	if (!s_replayCleared || s_returnMenuEscaped)
		return;
	s_returnMenuEscaped = TRUE;
	TheWindowManager->winSendInputMsg(window, GWM_CHAR, KEY_ESC, KEY_STATE_DOWN);
	std::fprintf(stderr, "TEST followup replay return menu drew and received Escape\n");
}

void RetailTestSwitches::verifyFramePacerDuringShutdown(Bool framePacerAlive)
{
	if (!testing() || framePacerAlive)
		return;
	std::fputs("TEST shutdown frame pacer missing\n", stderr);
	std::fflush(stderr);
	std::_Exit(EXIT_FAILURE);
}

void RetailTestSwitches::wallsDeleting()
{
	static const TestSwitch setting("GENERALSX_TEST_COUNT_WALL_REBUILDS");
	s_measuringWalls = setting.get() != nullptr;
	s_wallRebuilds = 0;
}

void RetailTestSwitches::wallCellsRebuilt()
{
	if (s_measuringWalls)
		++s_wallRebuilds;
}

void RetailTestSwitches::wallsSampled()
{
	if (!s_measuringWalls)
		return;
	std::fprintf(stderr, "TEST wall-batch-rebuilds %d\n", s_wallRebuilds);
	s_measuringWalls = FALSE;
}

void RetailTestSwitches::removeSpellBook()
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_REMOVE_SPELLBOOK");
	if (!setting.get())
		return;
	Player* owner = ThePlayerList->getLocalPlayer();
	Object* book = owner->getRetailSpellBook();
	if (!book)
	{
		std::fprintf(stderr, "TEST save-load spellbook was missing before removal\n");
		std::fflush(stderr);
		std::_Exit(1);
	}
	const UnsignedInt removed = static_cast<UnsignedInt>(book->getID());
	TheGameLogic->destroyObject(book);
	TheGameLogic->processDestroyList();
	if (owner->getRetailSpellBook())
	{
		std::fprintf(stderr, "TEST save-load spellbook removal failed\n");
		std::fflush(stderr);
		std::_Exit(1);
	}
	std::fprintf(stderr, "TEST save-load removed spellbook id=%u next=%u\n", removed,
		static_cast<UnsignedInt>(TheGameLogic->getObjectIDCounter()));
}

UnsignedInt RetailTestSwitches::featureMaxBuildFrames()
{
	if (s_hasSceneSetup)
		return s_sceneMaxBuildFrames;
	static const UnsignedInt launch = [] {
		if (RetailTestCommands::scenesActive())
			return RetailTestCommands::initialSceneMaxBuildFrames();
		const char* text = std::getenv("GENERALSX_FEATURE_MAX_BUILD_FRAMES");
		const std::string_view value(text ? text : "");
		UnsignedInt cap = 0;
		const auto parsed = std::from_chars(value.data(), value.data() + value.size(), cap);
		return parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() ? cap : 0u;
	}();
	return launch;
}

void RetailTestSwitches::resetForScene(const char* setup, UnsignedInt maxBuildFrames)
{
	s_setupApplied = FALSE;
	s_mapIniParticlesLoaded = FALSE;
	s_skirmishExited = FALSE;
	s_returnMenuEscaped = FALSE;
	s_replayCleared = FALSE;
	s_rngPreviousFrame = 0;
	s_rngOrdinal = 0;
	s_hasSceneSetup = TRUE;
	s_sceneSetup = setup ? setup : "";
	s_sceneMaxBuildFrames = maxBuildFrames;
}

void RetailTestSwitches::restoreSceneBaseGame(GameInfo& game)
{
	if (!s_hasBaseGame)
		return;
	for (Int i = 0; i < MAX_SLOTS; ++i)
	{
		if (GameSlot* slot = game.getSlot(i))
			*slot = s_baseSlots[i];
	}
	game.setLocalIP(s_baseLocalIP);
}

Bool RetailTestSwitches::verifyPowerScan()
{
	static const TestSwitch setting("GENERALSX_TEST_POWER_SCAN_VERIFY");
	return setting.get() && std::string_view(setting.get()) == "1";
}

Bool RetailTestSwitches::disableAISpecialPowers()
{
	static const TestSwitch setting("GENERALSX_TEST_NO_AI_SPECIAL_POWERS");
	return setting.get() && std::string_view(setting.get()) == "1";
}
