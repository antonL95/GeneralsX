#include "PreRTS.h"

#include "GameLogic/RetailTestSwitches.h"

#include "Common/GlobalData.h"
#include "Common/Money.h"
#include "Common/NameKeyGenerator.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "Common/PlayerTemplate.h"
#include "Common/RetailINIStartup.h"
#include "GameClient/GameWindow.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/KeyDefs.h"
#include "GameLogic/Damage.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Object.h"
#include "GameLogic/TerrainLogic.h"
#include "GameNetwork/GameInfo.h"

#include <cstdio>
#include <cstdlib>
#include <string>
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
}

void RetailTestSwitches::setupGame(GameInfo& game)
{
	if (!testing())
		return;
	static Bool applied = FALSE;
	static const TestSwitch setting("GENERALSX_TEST_SETUP");
	const char* value = setting.get();
	if (!value || applied)
		return;
	applied = TRUE;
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
		else if (key.size() > 6 && key.compare(0, 4, "slot") == 0 && key[5] == '.')
		{
			GameSlot* slot = game.getSlot(key[4] - '0');
			const std::string field = key.substr(6);
			if (field == "state")
				slot->m_state = setting == "closed" ? SLOT_CLOSED : setting == "player" ? SLOT_PLAYER : SLOT_RETAIL_BRUTAL_AI;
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

void RetailTestSwitches::loadMapINIParticles()
{
	if (!testing())
		return;
	static const TestSwitch setting("GENERALSX_TEST_MAP_INI_PARTICLES");
	static Bool loaded = FALSE;
	if (loaded || !setting.get())
		return;
	loaded = TRUE;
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
	static Bool exited = FALSE;
	static const TestSwitch setting("GENERALSX_TEST_EXIT_SKIRMISH_AT");
	const char* value = setting.get();
	if (exited || !value || std::strtoul(value, nullptr, 10) != frame || TheGameLogic->getGameMode() != GAME_SKIRMISH)
		return;
	exited = TRUE;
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
	static Bool escaped = FALSE;
	if (!s_replayCleared || escaped)
		return;
	escaped = TRUE;
	TheWindowManager->winSendInputMsg(window, GWM_CHAR, KEY_ESC, KEY_STATE_DOWN);
	std::fprintf(stderr, "TEST followup replay return menu drew and received Escape\n");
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
