#include "PreRTS.h"
#include "GameLogic/RetailTestCommands.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <thread>
#include <vector>

#include "Common/GameEngine.h"
#include "Common/GameState.h"
#include "Common/GlobalData.h"
#include "Common/MessageStream.h"
#include "Common/RandomValue.h"
#include "GameClient/MapUtil.h"
#include "GameLogic/FeatureFence.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RetailStepCrcLog.h"
#include "GameLogic/RetailTestSwitches.h"
#include "GameLogic/SceneManifest.h"
#include "GameNetwork/GameInfo.h"

namespace
{
bool s_manifestLoaded = false;
std::vector<SceneEntry> s_scenes;
std::size_t s_sceneIndex = 0;
bool s_sceneAnnounced = false;
bool s_sceneSwitchPending = false;
bool s_sceneLoadPending = false;
bool s_sceneLoadStarted = false;

const std::vector<SceneEntry>& manifest()
{
	if (s_manifestLoaded)
		return s_scenes;
	s_manifestLoaded = true;
	const char* path = std::getenv("GENERALSX_TEST_SCENES");
	if (!path || !*path)
		return s_scenes;
	std::ifstream file(path);
	std::string error = file ? std::string() : std::string("cannot open manifest");
	if (file)
		s_scenes = SceneManifest::parse(file, error);
	if (!error.empty())
	{
		std::fprintf(stderr, "TEST scene-error %s\n", error.c_str());
		std::fflush(stderr);
		std::exit(EXIT_FAILURE);
	}
	if (!s_scenes.empty())
		RetailStepCrcLog::queueScene(0, s_scenes[0].id.c_str());
	return s_scenes;
}

const SceneEntry* currentScene()
{
	const auto& scenes = manifest();
	return s_sceneIndex < scenes.size() ? &scenes[s_sceneIndex] : nullptr;
}

void leaveSkirmishGame()
{
	if (!TheSkirmishGameInfo || !TheSkirmishGameInfo->isInGame())
		return;
	if (TheSkirmishGameInfo->isGameInProgress())
		TheSkirmishGameInfo->endGame();
	else
		TheSkirmishGameInfo->leaveGame();
}

void resetSceneState(const SceneEntry& next)
{
	RetailTestSwitches::resetForScene(next.setup.c_str(), next.maxBuildFrames);
	FeatureFence::resetForScene();
	RetailTestCommands::resetFeatureCases();
	RetailTestCommands::resetMeasuredTimesWatch();
	RetailTestCommands::resetMeasuredDamageWatch();
	RetailTestCommands::resetMeasuredHeroWatch();
	RetailTestCommands::resetMeasuredIncomeWatch();
	RetailTestCommands::resetMeasuredMovementWatch();
	RetailTestCommands::clearPostDrain();
	RetailTestCommands::clearClientFrameWatches();
	RetailTestCommands::runSceneResets();
	RetailTestCommands::loadCommandFile(next.commandsPath.c_str());
}

void failScene(const SceneEntry& scene, const char* reason)
{
	std::fprintf(stderr, "TEST scene-error %s: %s %s\n", scene.id.c_str(), reason, scene.mapPath.c_str());
	std::fflush(nullptr);
	TheGameEngine->setQuitting(TRUE);
}

void startSceneGame(const SceneEntry& next, const MapMetaData& map)
{
	leaveSkirmishGame();
	TheSkirmishGameInfo->enterGame();
	RetailTestSwitches::restoreSceneBaseGame(*TheSkirmishGameInfo);
	TheSkirmishGameInfo->setSeed(next.seed);
	TheSkirmishGameInfo->setMap(map.m_fileName);
	TheSkirmishGameInfo->setMapCRC(map.m_CRC);
	TheSkirmishGameInfo->setMapSize(map.m_filesize);
	TheSkirmishGameInfo->startGame(0);

	TheWritableGlobalData->m_pendingFile = map.m_fileName;
	GameMessage* start = TheMessageStream->appendMessage(GameMessage::MSG_NEW_GAME);
	start->appendIntegerArgument(GAME_SKIRMISH);
	start->appendIntegerArgument(DIFFICULTY_NORMAL);
	start->appendIntegerArgument(0);
	InitRandom(TheSkirmishGameInfo->getSeed());
}

void sceneEnd(const RetailTestCommands::Context& ctx)
{
	const auto& scenes = manifest();
	if (scenes.empty() || s_sceneIndex >= scenes.size())
		return;
	const UnsignedInt crc = TheGameLogic ? TheGameLogic->getCRC(CRC_RECALC) : 0;
	std::fprintf(stderr, "TEST scene-end %s frame=%u crc=%08X\n", scenes[s_sceneIndex].id.c_str(), ctx.frame, crc);
	std::fflush(nullptr);
	RetailStepCrcLog::endScene(ctx.frame);

	if (s_sceneIndex + 1 >= scenes.size())
	{
		std::fprintf(stderr, "TEST frame %u: quit\n", ctx.frame);
		std::fflush(nullptr);
		TheGameEngine->setQuitting(TRUE);
		return;
	}

	RetailTestCommands::runSceneEndWatches(ctx.frame);

	++s_sceneIndex;
	s_sceneAnnounced = false;
	s_sceneSwitchPending = true;
	s_sceneLoadStarted = false;
	const SceneEntry& next = scenes[s_sceneIndex];
	const bool loads = !next.loadSave.empty();
	const MapMetaData* nextMap = !loads && TheMapCache ? TheMapCache->ensureRetailLaunchMap(next.mapPath.c_str()) : nullptr;
	if (!loads && (!nextMap || !TheSkirmishGameInfo))
	{
		failScene(next, "cannot launch map");
		return;
	}

	resetSceneState(next);
	RetailStepCrcLog::queueScene(s_sceneIndex, next.id.c_str());

	TheWritableGlobalData->m_initialFile.clear();
	TheGameLogic->exitGame();

	if (loads)
		s_sceneLoadPending = true;
	else
		startSceneGame(next, *nextMap);
}

void measuredPlant(const RetailTestCommands::Context&)
{
	if (!RetailTestCommands::scenesActive())
		return;
	const char* plant = std::getenv("GENERALSX_MEASURED_PLANT");
	if (!plant || !*plant)
		return;
	if (std::strcmp(plant, "crash") == 0)
		std::abort();
	if (std::strcmp(plant, "hang") == 0)
	{
		for (;;)
			std::this_thread::sleep_for(std::chrono::seconds(1));
	}
}
}

namespace RetailTestCommands
{
bool scenesActive()
{
	return !manifest().empty();
}

const char* initialSceneSetup()
{
	const auto& scenes = manifest();
	return scenes.empty() ? "" : scenes[0].setup.c_str();
}

Int initialSceneSeed()
{
	const auto& scenes = manifest();
	return scenes.empty() ? 0 : scenes[0].seed;
}

UnsignedInt initialSceneMaxBuildFrames()
{
	const auto& scenes = manifest();
	return scenes.empty() ? 0 : scenes[0].maxBuildFrames;
}

bool sceneSwitchPending()
{
	return s_sceneSwitchPending;
}

const char* currentSceneId()
{
	const SceneEntry* scene = currentScene();
	return scene ? scene->id.c_str() : "-";
}

const char* sceneRowsPath()
{
	if (scenesActive())
	{
		const SceneEntry* scene = currentScene();
		return scene && !scene->rowsPath.empty() ? scene->rowsPath.c_str() : nullptr;
	}
	static const char* const path = [] {
		const char* commands = std::getenv("GENERALSX_TEST_COMMANDS");
		const char* rows = std::getenv("GENERALSX_FEATURE_ROWS");
		return commands && *commands && rows && *rows ? rows : nullptr;
	}();
	return path;
}

void runSceneLoad()
{
	if (!s_sceneLoadPending || TheGameLogic->isInGame() || TheGameLogic->isClearingGameData())
		return;
	const SceneEntry& scene = *currentScene();
	s_sceneLoadPending = false;
	s_sceneLoadStarted = true;
	leaveSkirmishGame();
	delete TheSkirmishGameInfo;
	TheSkirmishGameInfo = nullptr;
	TheGameInfo = nullptr;
	while (GameMessage* stale = TheMessageStream->getFirstMessage())
	{
		TheMessageStream->removeMessage(stale);
		deleteInstance(stale);
	}
	TheWritableGlobalData->m_loadSaveGame = scene.loadSave.c_str();
	TheGameState->loadQueuedSaveGame();
	if (!TheGameLogic->isInGame())
		failScene(scene, "cannot load save");
}

void beginScene(unsigned int frame)
{
	const SceneEntry* scene = currentScene();
	if (!scene || s_sceneAnnounced)
		return;
	const bool loaded = !scene->loadSave.empty() && s_sceneIndex > 0;
	if (loaded ? !s_sceneLoadStarted : frame != 1)
		return;
	s_sceneAnnounced = true;
	s_sceneSwitchPending = false;
	const UnsignedInt crc = TheGameLogic ? TheGameLogic->getCRC(CRC_RECALC) : 0;
	std::fprintf(stderr, "TEST scene-begin %s crc=%08X\n", scene->id.c_str(), crc);
	std::fflush(stderr);
}

void registerRetailSceneTestCommands()
{
	registerAction("scene-end", sceneEnd);
	registerAction("measured-plant", measuredPlant);
}
}
