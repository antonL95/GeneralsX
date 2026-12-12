/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// GameEngine.cpp /////////////////////////////////////////////////////////////////////////////////
// Implementation of the Game Engine singleton
// Author: Michael S. Booth, April 2001

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/ActionManager.h"
#include "Common/AudioAffect.h"
#include "Common/BuildAssistant.h"
#include "Common/CRCDebug.h"
#include "Common/FramePacer.h"
#include "Common/PacingProbe.h"
#include "WWLib/syncclock.h"
#include "WW3D2/renderstats.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "Common/Radar.h"
#include "Common/PlayerTemplate.h"
#include "Common/Team.h"
#include "GameLogic/AISkirmishPlayer.h"
#include "GameLogic/BfmeMapScripts.h"
#include "Common/PlayerList.h"
#include "Common/Player.h"
#include "Common/GameAudio.h"
#include "GameClient/RetailClientAudio.h"
#include "WWLib/rtaccessrecorder.h"
#include "Common/GameEngine.h"
#include "Common/INI.h"
#include "GameLogic/RetailLogicBenchmark.h"
#include "GameLogic/RetailTerrainFire.h"
#include "GameLogic/RetailVictorySystem.h"
#include "Common/INIAudit.h"
#include "Common/RetailRegistryDump.h"
#include "Common/INIException.h"
#include "Common/MessageStream.h"
#include "Common/ThingFactory.h"
#include "Common/file.h"
#include "Common/FileSystem.h"
#include "Common/ArchiveFileSystem.h"
#include "Common/LocalFileSystem.h"
#include "Common/RetailFileLayers.h"
#include "Common/RetailINIStartup.h"
#include "GameClient/RetailEva.h"
#include "GameClient/RetailLargeGroupAudio.h"
#include "GameClient/RetailHudExtras.h"
#include "GameLogic/AttributeModifierStore.h"
#include "GameLogic/Module/RotwkModifierModules.h"
#include "GameLogic/CreateAHeroSystem.h"
#include "GameLogic/ExperienceLevelStore.h"
#include "GameLogic/LuaScriptEngine.h"
#include "Common/GlobalData.h"
#include "Common/PerfTimer.h"
#include "Common/RandomValue.h"
#include "Common/NameKeyGenerator.h"
#include "Common/ModuleFactory.h"
#include "Common/Debug.h"
#include "Common/GameState.h"
#include "Common/GameStateMap.h"
#include "GameClient/RetailMatchScreens.h"
#include "Common/Science.h"
#include "Common/FunctionLexicon.h"
#include "Common/CommandLine.h"
#include "Common/DamageFX.h"
#include "Common/MultiplayerSettings.h"
#include "Common/Recorder.h"
#include "Common/SpecialPower.h"
#include "Common/TerrainTypes.h"
#include "Common/Upgrade.h"
#include "Common/OptionPreferences.h"
#include "Common/Xfer.h"
#include "Common/XferCRC.h"
#include "Common/GameLOD.h"
#include "Common/Registry.h"
#include "Common/GameCommon.h"	// FOR THE ALLOW_DEBUG_CHEATS_IN_RELEASE #define

#include "GameLogic/Armor.h"
#include "GameLogic/AI.h"
#include "GameLogic/CrateSystem.h"
#include "GameLogic/Damage.h"
#include "GameLogic/VictoryConditions.h"
#include "GameLogic/ObjectCreationList.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/RetailTestCommands.h"
#include "GameLogic/RetailTestSwitches.h"
#include "GameLogic/RetailSkirmishProbe.h"
#include <algorithm>
#include <stdexcept>
#include "GameLogic/Locomotor.h"
#include "GameLogic/RankInfo.h"
#include "GameLogic/ScriptEngine.h"
#include "GameLogic/SidesList.h"

#include "GameClient/ClientInstance.h"
#include "GameClient/ControlBar.h"
#include "GameClient/Display.h"
#include "GameClient/FXList.h"
#include "GameClient/GameClient.h"

#include "GameClient/Keyboard.h"
#include "GameClient/Shell.h"
#include "GameClient/GameText.h"
#include "GameClient/ParticleSys.h"
#include "GameClient/Water.h"
#include "GameClient/TerrainRoads.h"
#include "GameClient/MetaEvent.h"
#include "GameClient/MapUtil.h"
#include "GameClient/GameWindowManager.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/Drawable.h"
#include "GameClient/GUICallbacks.h"
#include "GameClient/UiTest.h"

#include "GameNetwork/NetworkInterface.h"
#include "GameNetwork/GameInfo.h"
#include "GameNetwork/LANAPI.h"

#include "Common/version.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>


//-------------------------------------------------------------------------------------------------

#ifdef DEBUG_CRC
class DeepCRCSanityCheck : public SubsystemInterface
{
public:
	DeepCRCSanityCheck() {}
	virtual ~DeepCRCSanityCheck() {}

	virtual void init() {}
	virtual void reset();
	virtual void update() {}

protected:
};

DeepCRCSanityCheck *TheDeepCRCSanityCheck = nullptr;

void DeepCRCSanityCheck::reset()
{
	static Int timesThrough = 0;
	static UnsignedInt lastCRC = 0;

	AsciiString fname;
	fname.format("%sCRCAfter%dMaps.dat", TheGlobalData->getPath_UserData().str(), timesThrough);
	UnsignedInt thisCRC = TheGameLogic->getCRC( CRC_RECALC, fname );

	DEBUG_LOG(("DeepCRCSanityCheck: CRC is %X", thisCRC));
	DEBUG_ASSERTCRASH(timesThrough == 0 || thisCRC == lastCRC,
		("CRC after reset did not match beginning CRC!\nNetwork games won't work after this.\nOld: 0x%8.8X, New: 0x%8.8X",
		lastCRC, thisCRC));
	lastCRC = thisCRC;

	timesThrough++;
}
#endif // DEBUG_CRC

//-------------------------------------------------------------------------------------------------
/// The GameEngine singleton instance
GameEngine *TheGameEngine = nullptr;

//-------------------------------------------------------------------------------------------------
SubsystemInterfaceList* TheSubsystemList = nullptr;

static UnsignedInt crcHarnessSnapshot(Snapshot* snapshot)
{
	XferCRC xfer;
	xfer.open("crcHarness");
	xfer.xferSnapshot(snapshot);
	xfer.close();
	return xfer.getCRC();
}

static UnsignedInt crcHarnessKindOf(KindOfMaskType mask, Bool fullWidth)
{
	XferCRC xfer;
	xfer.open("crcHarness");
	if (fullWidth)
		xfer.xferUser(&mask, sizeof(mask));
	else
		mask.xfer(&xfer);
	xfer.close();
	return xfer.getCRC();
}

static void runCrcHarnessIfRequested()
{
	const char* path = std::getenv("GENERALSX_CRC_HARNESS");
	if (path == nullptr || *path == '\0')
		return;
	FILE* file = std::fopen(path, "w");
	if (file == nullptr)
		std::_Exit(2);

	std::fprintf(file, "info\tkindof_count\t%d\n", (Int)KINDOF_COUNT);
	std::fprintf(file, "info\tkindof_bytes\t%d\n", (Int)sizeof(KindOfMaskType));
	std::fprintf(file, "crc\tini\t%08X\n", TheGlobalData->m_iniCRC);

	KindOfMaskType valid;
	valid.set(KINDOF_INFANTRY);
	valid.set(KINDOF_VEHICLE);
	valid.set(KINDOF_NO_ATTACK_WARNING);
	KindOfMaskType invalid;
	invalid.set(KINDOF_STRUCTURE);
	invalid.set(KINDOF_AIRCRAFT);
	std::fprintf(file, "crc\tkindof_empty\t%08X\n", crcHarnessKindOf(KindOfMaskType(), FALSE));
	std::fprintf(file, "crc\tkindof_valid\t%08X\n", crcHarnessKindOf(valid, FALSE));
	std::fprintf(file, "crc\tkindof_invalid\t%08X\n", crcHarnessKindOf(invalid, FALSE));
	std::fprintf(file, "info\tkindof_valid_whole_mask\t%08X\n", crcHarnessKindOf(valid, TRUE));

	Player* player = ThePlayerList->getNeutralPlayer();
	std::fprintf(file, "crc\tplayer_plain\t%08X\n", crcHarnessSnapshot(player));

	std::fprintf(file, "crc\tplayer_list\t%08X\n", crcHarnessSnapshot(ThePlayerList));

	std::fclose(file);
	std::_Exit(0);
}

static Int findRetailSkirmishFaction(const char* name)
{
	Int firstPlayable = PLAYERTEMPLATE_RANDOM;
	for (Int i = 0; i < ThePlayerTemplateStore->getPlayerTemplateCount(); ++i)
	{
		const PlayerTemplate* faction = ThePlayerTemplateStore->getNthPlayerTemplate(i);
		if (!faction->isPlayableSide())
			continue;
		if (faction->getName() == name)
			return i;
		if (firstPlayable == PLAYERTEMPLATE_RANDOM)
			firstPlayable = i;
	}
	return firstPlayable;
}

static void startRetailFileSkirmish(const MapMetaData& map)
{
	delete TheSkirmishGameInfo;
	TheSkirmishGameInfo = NEW SkirmishGameInfo;
	TheSkirmishGameInfo->enterGame();
	TheSkirmishGameInfo->setSeed(0);

	if (RetailSkirmishProbe::configure(*TheSkirmishGameInfo))
	{
		TheSkirmishGameInfo->setMap(map.m_fileName);
		TheSkirmishGameInfo->setMapCRC(map.m_CRC);
		TheSkirmishGameInfo->setMapSize(map.m_filesize);
		TheSkirmishGameInfo->startGame(0);
		return;
	}

	GameSlot human;
	human.setState(SLOT_PLAYER, UnicodeString(L"Player"));
	human.setStartPos(0);
	human.setColor(0);
	const char *factions = std::getenv("GENERALSX_RETAIL_SKIRMISH_FACTIONS");
	std::string humanFaction = "FactionMen";
	std::string aiFaction = "FactionMordor";
	if (factions)
	{
		const char *comma = std::strchr(factions, ',');
		if (comma)
		{
			humanFaction.assign(factions, comma - factions);
			aiFaction.assign(comma + 1);
		}
	}
	human.setPlayerTemplate(findRetailSkirmishFaction(humanFaction.c_str()));
	TheSkirmishGameInfo->setSlot(0, human);
	TheSkirmishGameInfo->setLocalIP(human.getIP());

	const char *opponent = std::getenv("GENERALSX_RETAIL_SKIRMISH_AI");
	if (map.m_numPlayers >= 2 && opponent && (std::strcmp(opponent, "1") == 0 || std::strcmp(opponent, "brutal") == 0))
	{
		GameSlot ai;
		ai.setState(std::strcmp(opponent, "brutal") == 0 ? SLOT_RETAIL_BRUTAL_AI : SLOT_EASY_AI);
		ai.setStartPos(1);
		ai.setColor(1);
		ai.setPlayerTemplate(findRetailSkirmishFaction(aiFaction.c_str()));
		TheSkirmishGameInfo->setSlot(1, ai);
	}
	TheSkirmishGameInfo->setMap(map.m_fileName);
	TheSkirmishGameInfo->setMapCRC(map.m_CRC);
	TheSkirmishGameInfo->setMapSize(map.m_filesize);
	if (std::getenv("GENERALSX_TEST_PKG18_SELECTION") && !RetailTestCommands::configurePackage18Match(*TheSkirmishGameInfo))
		throw std::runtime_error("Package 18 test setup was rejected");
	TheSkirmishGameInfo->startGame(0);
}

//-------------------------------------------------------------------------------------------------
template<class SUBSYSTEM>
void initSubsystem(
	SUBSYSTEM*& sysref,
	AsciiString name,
	SUBSYSTEM* sys,
	Xfer *pXfer,
	const char* path1 = nullptr,
	const char* path2 = nullptr)
{
	sysref = sys;
	if (sys && (path1 || path2) && RetailINIStartup::hasSubsystem(name.str()))
	{
		TheSubsystemList->initSubsystem(sys, nullptr, nullptr, pXfer, name);
		RetailINIStartup::loadSubsystem(name.str(), pXfer);
	}
	else
		TheSubsystemList->initSubsystem(sys, path1, path2, pXfer, name);
}

//-------------------------------------------------------------------------------------------------
extern HINSTANCE ApplicationHInstance;  ///< our application instance
// TheSuperHackers @build fighter19 11/02/2026 COM module (Windows-only)
#ifdef _WIN32
extern CComModule _Module;
#endif

//-------------------------------------------------------------------------------------------------
static void updateTGAtoDDS();

//-------------------------------------------------------------------------------------------------
static void updateWindowTitle()
{
	// TheSuperHackers @tweak Now prints product and version information in the Window title.

	DEBUG_ASSERTCRASH(TheVersion != nullptr, ("TheVersion is null"));
	DEBUG_ASSERTCRASH(TheGameText != nullptr, ("TheGameText is null"));

	UnicodeString title;

	if (rts::ClientInstance::getInstanceId() > 1u)
	{
		UnicodeString str;
		str.format(L"Instance:%.2u", rts::ClientInstance::getInstanceId());
		title.concat(str);
	}

	UnicodeString productString = TheVersion->getUnicodeProductString();

	if (!productString.isEmpty())
	{
		if (!title.isEmpty())
			title.concat(L" ");
		title.concat(productString);
	}

	const WideChar* defaultGameTitle = L"Command and Conquer Generals Zero Hour";
	UnicodeString gameTitle = TheGameText->FETCH_OR_SUBSTITUTE("GUI:Command&ConquerGenerals", defaultGameTitle);

	if (!gameTitle.isEmpty())
	{
		UnicodeString gameTitleFinal;
		UnicodeString gameVersion = TheVersion->getUnicodeVersion();

		if (productString.isEmpty())
		{
			gameTitleFinal = gameTitle;
		}
		else
		{
			UnicodeString gameTitleFormat = TheGameText->FETCH_OR_SUBSTITUTE("Version:GameTitle", L"for %ls");
			gameTitleFinal.format(gameTitleFormat.str(), gameTitle.str());
		}

		if (!title.isEmpty())
			title.concat(L" ");
		title.concat(gameTitleFinal.str());
		title.concat(L" ");
		title.concat(gameVersion.str());
	}

	if (!title.isEmpty())
	{
		AsciiString titleA;
		titleA.translate(title);	//get ASCII version for Win 9x

		extern HWND ApplicationHWnd;  ///< our application window handle
		if (ApplicationHWnd) {
// TheSuperHackers @build fighter19 11/02/2026 SetWindowText is Windows-only
#ifdef _WIN32
			//Set it twice because Win 9x does not support SetWindowTextW.
			::SetWindowText(ApplicationHWnd, titleA.str());
			::SetWindowTextW(ApplicationHWnd, title.str());
#else
			// Linux: SDL3 handles window title (set via SDL_SetWindowTitle if needed)
#endif
		}
	}
}

//-------------------------------------------------------------------------------------------------
GameEngine::GameEngine()
{
	// initialize to non garbage values
	m_logicTimeAccumulator = 0.0f;
	m_quitting = FALSE;
	m_isActive = FALSE;

// TheSuperHackers @build fighter19 11/02/2026 COM initialization (Windows-only)
#ifdef _WIN32
	_Module.Init(nullptr, ApplicationHInstance, nullptr);
#endif
}

//-------------------------------------------------------------------------------------------------
GameEngine::~GameEngine()
{
	RetailTestSwitches::verifyFramePacerDuringShutdown(TheFramePacer != nullptr);
	if (TheDisplay)
		TheDisplay->quiesceRenderThread();

	delete TheMapCache;
	TheMapCache = nullptr;

//	delete TheShell;
//	TheShell = nullptr;



	// TheSuperHackers @fix helmutbuhler 03/06/2025
	// Reset all subsystems before deletion to prevent crashing due to cross dependencies.
	reset();

	RetailEva::unload();
	TheSubsystemList->shutdownAll();
	delete TheSubsystemList;
	TheSubsystemList = nullptr;

	delete TheSkirmishGameInfo;
	TheSkirmishGameInfo = nullptr;

	delete TheNetwork;
	TheNetwork = nullptr;

	delete TheCommandList;
	TheCommandList = nullptr;

	delete TheNameKeyGenerator;
	TheNameKeyGenerator = nullptr;

	delete TheFileSystem;
	TheFileSystem = nullptr;

	delete TheGameLODManager;
	TheGameLODManager = nullptr;

	Drawable::killStaticImages();

// TheSuperHackers @build fighter19 11/02/2026 COM termination (Windows-only)
#ifdef _WIN32
	_Module.Term();
#endif

#ifdef PERF_TIMERS
	PerfGather::termPerfDump();
#endif
}

//-------------------------------------------------------------------------------------------------
Bool GameEngine::isTimeFrozen()
{
	// TheSuperHackers @fix The time can no longer be frozen in Network games. It would disconnect the player.
	if (TheNetwork != nullptr)
		return false;

	if (TheTacticalView != nullptr)
	{
		if (TheTacticalView->isTimeFrozen() && !TheTacticalView->isCameraMovementFinished())
			return true;
	}

	if (TheScriptEngine != nullptr)
	{
		if (TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript())
			return true;
	}

	return false;
}

//-------------------------------------------------------------------------------------------------
Bool GameEngine::isGameHalted()
{
	if (TheNetwork != nullptr)
	{
		if (TheNetwork->isStalling())
			return true;
	}
	else
	{
		if (TheGameLogic != nullptr && TheGameLogic->isGamePaused())
			return true;
	}

	return false;
}

/** -----------------------------------------------------------------------------------------------
 * Initialize the game engine by initializing the GameLogic and GameClient.
 */
void GameEngine::init()
{
	if (RetailFileLayers::baseDirectory().isEmpty())
	{
		fprintf(stderr, "-bfme2 <install folder> is required\n");
		exit(1);
	}

	try {
		//create an INI object to use for loading stuff
		INI ini;

#ifdef DEBUG_LOGGING
		if (TheVersion)
		{
			DEBUG_LOG(("================================================================================"));
			DEBUG_LOG(("Generals version %s", TheVersion->getAsciiVersion().str()));
			DEBUG_LOG(("Build date: %s", TheVersion->getAsciiBuildTime().str()));
			DEBUG_LOG(("Build location: %s", TheVersion->getAsciiBuildLocation().str()));
			DEBUG_LOG(("Build user: %s", TheVersion->getAsciiBuildUser().str()));
			DEBUG_LOG(("Build git revision: %s", TheVersion->getAsciiGitCommitCount().str()));
			DEBUG_LOG(("Build git version: %s", TheVersion->getAsciiGitTagOrHash().str()));
			DEBUG_LOG(("Build git commit time: %s", TheVersion->getAsciiGitCommitTime().str()));
			DEBUG_LOG(("Build git commit author: %s", Version::getGitCommitAuthorName()));
			DEBUG_LOG(("================================================================================"));
		}
#endif

	#if defined(PERF_TIMERS) || defined(DUMP_PERF_STATS)
		DEBUG_LOG(("Calculating CPU frequency for performance timers."));
		InitPrecisionTimer();
	#endif
	#ifdef PERF_TIMERS
		PerfGather::initPerfDump("AAAPerfStats", PerfGather::PERF_NETTIME);
	#endif




	#ifdef DUMP_PERF_STATS////////////////////////////////////////////////////////////
	__int64 startTime64;//////////////////////////////////////////////////////////////
	__int64 endTime64,freq64;///////////////////////////////////////////////////////////
	GetPrecisionTimerTicksPerSec(&freq64);///////////////////////////////////////////////
	GetPrecisionTimer(&startTime64);////////////////////////////////////////////////////
  char Buf[256];//////////////////////////////////////////////////////////////////////
	#endif//////////////////////////////////////////////////////////////////////////////


		TheSubsystemList = MSGNEW("GameEngineSubsystem") SubsystemInterfaceList;

		TheSubsystemList->addSubsystem(this);

		// initialize the random number system
		InitRandom();

		// Create the low-level file system interface
		TheFileSystem = createFileSystem();

		// not part of the subsystem list, because it should normally never be reset!
		TheNameKeyGenerator = MSGNEW("GameEngineSubsystem") NameKeyGenerator;
		TheNameKeyGenerator->init();


    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheNameKeyGenerator  = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		// not part of the subsystem list, because it should normally never be reset!
		TheCommandList = MSGNEW("GameEngineSubsystem") CommandList;
		TheCommandList->init();

    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheCommandList  = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		XferCRC xferCRC;
		xferCRC.open("lightCRC");


		initSubsystem(TheLocalFileSystem, "TheLocalFileSystem", createLocalFileSystem(), nullptr);


    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheLocalFileSystem  = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		initSubsystem(TheArchiveFileSystem, "TheArchiveFileSystem", createArchiveFileSystem(), nullptr); // this MUST come after TheLocalFileSystem creation

    	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheArchiveFileSystem  = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		CommandLine::parseCommandLineForModInit();
		TheArchiveFileSystem->loadMods();
		RetailINIStartup::loadLegend();

		DEBUG_ASSERTCRASH(TheWritableGlobalData,("TheWritableGlobalData expected to be created"));

	// GeneralsX @feature felipebraz 08/06/2026 Auto-create SagePatch.ini in user data dir with defaults.
	// This replaces the run.sh copy approach with engine-managed defaults.
	const auto loadSagePatch = [&ini]() -> bool
	{
		AsciiString sagePatchPath = TheWritableGlobalData->getPath_UserData();
		sagePatchPath.concat("SagePatch.ini");

		if (!TheLocalFileSystem->doesFileExist(sagePatchPath.str()))
		{
			FILE *f = fopen(sagePatchPath.str(), "w");
			if (f)
			{
				fprintf(f,
				"; -----------------------------------------------------------------------------\n"
				"; SagePatch - Casual QoL overrides for GeneralsX\n"
				";\n"
				"; Loaded by the engine after the BIG-archived Data/INI/GameData.ini, so values here\n"
				"; override (not append to) the originals. A loose Data/INI/GameData.ini that you author\n"
				"; yourself is applied after this file and therefore still wins over it.\n"
				"; -----------------------------------------------------------------------------\n"
				"\n"
				"GameData\n"
				"  ; Slightly higher than vanilla (310); further out without seeing past the map border.\n"
				"  MaxCameraHeight = 350.0\n"
				"  ; Slightly lower than vanilla (120) so casual zoom-in feels useful.\n"
				"  MinCameraHeight = 100.0\n"
					"  ; Still soft-disabled so the user can push past max without a hard clamp.\n"
					"  EnforceMaxCameraHeight = No\n"
					"  ; Keyboard scroll - vanilla 0.5 is sluggish, double it.\n"
					"  KeyboardScrollSpeedFactor = 1.0\n"
					"  ; ~5%% more terrain drawn at max zoom to fix terrain pop-in.\n"
					"  TerrainDrawDistanceScale = 1.05\n"
					// GeneralsX @tweak felipebraz 20/06/2026 Default render FPS limit to 60 FPS in SagePatch.ini
					"  UseFPSLimit = Yes\n"
					"  FramesPerSecondLimit = 60\n"
					"End\n"
				);
				fclose(f);
			}
		}

		if (TheLocalFileSystem->doesFileExist(sagePatchPath.str()))
		{
			std::string buffer;
			if (FILE* f = fopen(sagePatchPath.str(), "rb"))
			{
				const long size = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
				if (size >= 0 && fseek(f, 0, SEEK_SET) == 0)
				{
					buffer.resize(static_cast<std::size_t>(size));
					if (fread(buffer.data(), 1, buffer.size(), f) != buffer.size())
						buffer.clear();
				}
				fclose(f);
			}
			if (!buffer.empty() && buffer.find("FramesPerSecondLimit") == std::string::npos)
			{
				const std::size_t end = buffer.find("End");
				if (end != std::string::npos)
				{
					buffer.resize(end);
					if (FILE* fw = fopen(sagePatchPath.str(), "wb"))
					{
						fprintf(fw, "%s  UseFPSLimit = Yes\n  FramesPerSecondLimit = 60\nEnd\n", buffer.c_str());
						fclose(fw);
					}
				}
			}

			ini.load(sagePatchPath, INI_LOAD_OVERWRITE, nullptr);
			return true;
		}
		return false;
	};

	const char* const gameDataPath = "Data\\INI\\GameData.ini";
	const bool hasLooseGameData = TheFileSystem->doesFileExist(gameDataPath);
	if (RetailINIStartup::hasSubsystem("TheWritableGlobalData"))
	{
		initSubsystem(TheWritableGlobalData, "TheWritableGlobalData", TheWritableGlobalData, nullptr);
		bool appliedSagePatch = false;
		RetailINIStartup::visitSubsystemFiles("TheWritableGlobalData", [&](const char* path) {
			std::string iniPath(path);
			std::replace(iniPath.begin(), iniPath.end(), '/', '\\');
			if (hasLooseGameData && !appliedSagePatch && stricmp(iniPath.c_str(), gameDataPath) == 0)
			{
				loadSagePatch();
				appliedSagePatch = true;
			}
			ini.load(path, INI_LOAD_OVERWRITE, &xferCRC);
		});
		TheWritableGlobalData->parseCustomDefinition();
		if (!appliedSagePatch)
			loadSagePatch();
	}
	else
	{
		initSubsystem(TheWritableGlobalData, "TheWritableGlobalData", TheWritableGlobalData, &xferCRC, "Data\\INI\\Default\\GameData", "Data\\INI\\GameData");
		TheWritableGlobalData->parseCustomDefinition();
		if (loadSagePatch() && hasLooseGameData)
			ini.load(gameDataPath, INI_LOAD_OVERWRITE, nullptr);
	}
	TheFileSystem->mountRetailMod();
	RetailINIStartup::loadFile("Data\\INI\\Default\\Water.ini", &xferCRC);
	RetailINIStartup::loadFile("Data\\INI\\Water.ini", &xferCRC);
	RetailTerrainFire::loadVisualSettings(&xferCRC);
	RetailINIStartup::loadEnvironment();

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After  TheWritableGlobalData = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////



	#if defined(RTS_DEBUG)
		// If we're in Debug, load the Debug settings as well.
		if (!RetailINIStartup::hasSubsystem("TheWritableGlobalData"))
			ini.loadFileDirectory("Data\\INI\\GameDataDebug", INI_LOAD_OVERWRITE, nullptr);
	#endif

		// special-case: parse command-line parameters after loading global data
		CommandLine::parseCommandLineForEngineInit();
		TheWritableGlobalData->m_viewportHeightScale = 1.0f;

		// doesn't require resets so just create a single instance here.
		TheGameLODManager = MSGNEW("GameEngineSubsystem") GameLODManager;
		TheGameLODManager->init();

		// after parsing the command line, we may want to perform dds stuff. Do that here.
		if (TheGlobalData->m_shouldUpdateTGAToDDS) {
			// update any out of date targas here.
			updateTGAtoDDS();
		}

		// read the water settings from INI (must do prior to initing GameClient, apparently)

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After water INI's = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


#ifdef DEBUG_CRC
		initSubsystem(TheDeepCRCSanityCheck, "TheDeepCRCSanityCheck", MSGNEW("GameEngineSubystem") DeepCRCSanityCheck, nullptr);
#endif // DEBUG_CRC
		const auto initLanguage = [] {
			initSubsystem(TheGlobalLanguageData,"TheGlobalLanguageData", MSGNEW("GameEngineSubsystem") GlobalLanguage, nullptr);
			TheGlobalLanguageData->parseCustomDefinition();
		};
		const auto initAudio = [this] {
			initSubsystem(TheAudio,"TheAudio", createAudioManager(TheGlobalData->m_headless), nullptr);
			if (!TheAudio->isMusicAlreadyLoaded())
				setQuitting(TRUE);
		};
		initLanguage();
		initSubsystem(TheGameText, "TheGameText", CreateGameTextInterface(), nullptr);
		updateWindowTitle();
		RetailINIStartup::loadSubsystem("TheGameText");
		initAudio();
		RetailEva::load();
		RetailLargeGroupAudio::load();

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheGameText = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////

		initSubsystem(TheScienceStore,"TheScienceStore", MSGNEW("GameEngineSubsystem") ScienceStore(), &xferCRC, "Data\\INI\\Default\\Science", "Data\\INI\\Science");
		initSubsystem(TheUpgradeCenter,"TheUpgradeCenter", MSGNEW("GameEngineSubsystem") UpgradeCenter, &xferCRC, "Data\\INI\\Default\\Upgrade", "Data\\INI\\Upgrade");
		initSubsystem(TheMultiplayerSettings,"TheMultiplayerSettings", MSGNEW("GameEngineSubsystem") MultiplayerSettings(), &xferCRC, "Data\\INI\\Default\\Multiplayer", "Data\\INI\\Multiplayer");
		initSubsystem(TheTerrainTypes,"TheTerrainTypes", MSGNEW("GameEngineSubsystem") TerrainTypeCollection(), &xferCRC, "Data\\INI\\Default\\Terrain", "Data\\INI\\Terrain");
		initSubsystem(TheTerrainRoads,"TheTerrainRoads", MSGNEW("GameEngineSubsystem") TerrainRoadCollection(), &xferCRC, "Data\\INI\\Default\\Roads", "Data\\INI\\Roads");
		if (!RetailINIStartup::loadSubsystem("TheGlobalWeatherSystem", &xferCRC))
		{
			ini.loadFileDirectory("Data\\INI\\Default\\Weather", INI_LOAD_OVERWRITE, &xferCRC);
			ini.loadFileDirectory("Data\\INI\\Weather", INI_LOAD_OVERWRITE, &xferCRC);
		}
	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheGlobalLanguageData = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheAudio = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		initSubsystem(TheFunctionLexicon,"TheFunctionLexicon", createFunctionLexicon(), nullptr);
		initSubsystem(TheModuleFactory,"TheModuleFactory", createModuleFactory(), nullptr);
		TheNameKeyGenerator->dumpIfRequested("moduleFactory");
		initSubsystem(TheMessageStream,"TheMessageStream", createMessageStream(), nullptr);
		initSubsystem(TheSidesList,"TheSidesList", MSGNEW("GameEngineSubsystem") SidesList(), nullptr);
		initSubsystem(TheRankInfoStore,"TheRankInfoStore", MSGNEW("GameEngineSubsystem") RankInfoStore(), &xferCRC, nullptr, "Data\\INI\\Rank");
		RetailINIStartup::loadSubsystem("ThePlayerAITypeSet", &xferCRC, "PlayerAIType", BfmeMapScripts::parsePlayerAIType);
		initSubsystem(ThePlayerTemplateStore,"ThePlayerTemplateStore", MSGNEW("GameEngineSubsystem") PlayerTemplateStore(), &xferCRC, "Data\\INI\\Default\\PlayerTemplate", "Data\\INI\\PlayerTemplate");
		initSubsystem(TheParticleSystemManager,"TheParticleSystemManager", createParticleSystemManager(TheGlobalData->m_headless), nullptr);

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheParticleSystemManager = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		initSubsystem(TheFXListStore,"TheFXListStore", MSGNEW("GameEngineSubsystem") FXListStore(), &xferCRC, "Data\\INI\\Default\\FXList", "Data\\INI\\FXList");
		// GeneralsX @feature fbraz3 08/10/2026 Load dynamic light pulses for explosions & superweapons without altering multiplayer CRC
		if (TheFileSystem && TheFileSystem->doesFileExist("Data\\INI\\FXListGeneralsX.ini"))
		{
			try
			{
				INI iniGeneralsX;
				iniGeneralsX.load(AsciiString("Data\\INI\\FXListGeneralsX.ini"), INI_LOAD_OVERWRITE, nullptr);
			}
			catch (const INIException& ex)
			{
				fprintf(stderr, "[INI] WARNING: Failed to load Data\\INI\\FXListGeneralsX.ini: %s\n", ex.mFailureMessage ? ex.mFailureMessage : "");
				fflush(stderr);
			}
			catch (...)
			{
				fprintf(stderr, "[INI] WARNING: Unexpected exception loading Data\\INI\\FXListGeneralsX.ini\n");
				fflush(stderr);
			}
		}
		initSubsystem(TheWeaponStore,"TheWeaponStore", MSGNEW("GameEngineSubsystem") WeaponStore(), &xferCRC, nullptr, "Data\\INI\\Weapon");
		initSubsystem(TheObjectCreationListStore,"TheObjectCreationListStore", MSGNEW("GameEngineSubsystem") ObjectCreationListStore(), &xferCRC, "Data\\INI\\Default\\ObjectCreationList", "Data\\INI\\ObjectCreationList");
		initSubsystem(TheLocomotorStore,"TheLocomotorStore", MSGNEW("GameEngineSubsystem") LocomotorStore(), &xferCRC, nullptr, "Data\\INI\\Locomotor");
		initSubsystem(TheSpecialPowerStore,"TheSpecialPowerStore", MSGNEW("GameEngineSubsystem") SpecialPowerStore(), &xferCRC, "Data\\INI\\Default\\SpecialPower", "Data\\INI\\SpecialPower");
		initSubsystem(TheDamageFXStore,"TheDamageFXStore", MSGNEW("GameEngineSubsystem") DamageFXStore(), &xferCRC, nullptr, "Data\\INI\\DamageFX");
		initSubsystem(TheArmorStore,"TheArmorStore", MSGNEW("GameEngineSubsystem") ArmorStore(), &xferCRC, nullptr, "Data\\INI\\Armor");
		initSubsystem(TheBuildAssistant,"TheBuildAssistant", MSGNEW("GameEngineSubsystem") BuildAssistant, nullptr);


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheBuildAssistant = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////



		RetailClientAudio::loadCrowdResponses();
		for (const char* name : {
			"TheLivingWorldAutoResolveArmorStore",
			"TheLivingWorldAutoResolveWeaponStore",
			"TheLivingWorldAutoResolveBodyStore",
			"TheLivingWorldAutoResolveLeadershipStore",
			"TheLivingWorldAutoResolveCombatChainStore",
			"TheLivingWorldAutoResolveHandicapStore",
			"TheMissionObjectiveTracker"})
			RetailINIStartup::preprocessSubsystem(name);
		EmotionTrackerUpdate::clearEmotionNuggets();
		if (!RetailINIStartup::loadSubsystem("TheEmotionSystem", &xferCRC))
			RetailINIStartup::loadFile("Data\\INI\\Emotions.ini", &xferCRC);
		initSubsystem(TheThingFactory,"TheThingFactory", createThingFactory(), &xferCRC, "Data\\INI\\Default\\Object", "Data\\INI\\Object");
		initSubsystem(TheAttributeModifierStore, "TheAttributeModifierStore", MSGNEW("GameEngineSubsystem") AttributeModifierStore(), nullptr);
		RetailINIStartup::loadFile("Data\\INI\\Stances.ini", &xferCRC);
		RetailINIStartup::loadFile("Data\\INI\\FormationAssistant.ini", &xferCRC);
		RetailINIStartup::preprocessSubsystem("TheLightPointSystem");
		ExperienceLevelStore::load();
		for (const char* name : {
			"TheLivingWorldPlayerTemplateStore",
			"TheLivingWorldAITemplateStore",
			"TheLivingWorldRegionEffectsManagerStore",
			"TheLivingWorldManager",
			"TheLivingWorldLogic"})
			RetailINIStartup::preprocessSubsystem(name);

	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheThingFactory = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////

		TheNameKeyGenerator->dumpIfRequested("thingFactory");
		if (m_luaScriptEngine && !m_luaScriptEngine->load(xferCRC))
			m_luaScriptEngine.reset();
		RetailNotification::load();
		initSubsystem(TheRetailCommandCatalog, "TheRetailCommandCatalog", NEW CommandCatalog, nullptr);
		initSubsystem(TheGameClient,"TheGameClient", createGameClient(), nullptr);
		TheNameKeyGenerator->dumpIfRequested("gameClient");



	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheGameClient = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		RetailINIStartup::preprocessSubsystem("TheLinearCampaignManager");
		initSubsystem(TheAI,"TheAI", MSGNEW("GameEngineSubsystem") AI(), &xferCRC, "Data\\INI\\Default\\AIData", "Data\\INI\\AIData");
		if (!RetailINIStartup::loadSubsystem("TheAttributeModifierStore", &xferCRC))
			ini.loadFileDirectory("Data\\INI\\AttributeModifier", INI_LOAD_OVERWRITE, &xferCRC);
		TheAttributeModifierStore->markDefaults();
		initSubsystem(TheGameLogic,"TheGameLogic", createGameLogic(), nullptr);
		RetailINIStartup::loadSubsystem("TheScriptEngine", &xferCRC);
		initSubsystem(TheTeamFactory,"TheTeamFactory", MSGNEW("GameEngineSubsystem") TeamFactory(), nullptr);
		initSubsystem(TheCrateSystem,"TheCrateSystem", MSGNEW("GameEngineSubsystem") CrateSystem(), &xferCRC, "Data\\INI\\Default\\Crate", "Data\\INI\\Crate");
		initSubsystem(ThePlayerList,"ThePlayerList", MSGNEW("GameEngineSubsystem") PlayerList(), nullptr);
		initSubsystem(TheRecorder,"TheRecorder", createRecorder(), nullptr);
		initSubsystem(TheRadar,"TheRadar", createRadar(TheGlobalData->m_headless), nullptr);
		initSubsystem(TheVictoryConditions,"TheVictoryConditions", createVictoryConditions(), nullptr);



	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheVictoryConditions = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		if (RetailINIStartup::hasSubsystem("TheMetaMap"))
		{
			initSubsystem(TheMetaMap,"TheMetaMap", MSGNEW("GameEngineSubsystem") MetaMap(), nullptr);
			RetailINIStartup::loadFile("CommandMap.ini");
			RetailINIStartup::loadSubsystem("TheMetaMap", nullptr, "DebugCommandMap", MetaMap::parseDebugMetaMap);
		}
		else
		{
			AsciiString fname = "CommandMap";
			initSubsystem(TheMetaMap,"TheMetaMap", MSGNEW("GameEngineSubsystem") MetaMap(), nullptr, fname.str(), "Data\\INI\\CommandMap");
		}

#if defined(RTS_DEBUG)
		if (!RetailINIStartup::hasSubsystem("TheMetaMap"))
			ini.loadFileDirectory("Data\\INI\\CommandMapDebug", INI_LOAD_MULTIFILE, nullptr);
#endif

#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
		ini.loadFileDirectory("Data\\INI\\CommandMapDemo", INI_LOAD_MULTIFILE, nullptr, INI::LoadFlags_SearchSubDirs); // Added in Zero Hour
#endif

		TheMetaMap->generateMetaMap();
		TheMetaMap->verifyMetaMap();

		CreateAHeroSystem::loadHouseColors();
		for (const char* name : {
			"TheMeshInstancingManager",
			"TheLivingWorldCampaignManager"})
			RetailINIStartup::preprocessSubsystem(name);
		TheGameLogic->getRetailVictorySystem().loadSettings(&xferCRC);
		RetailTerrainFire::loadLogicSettings(&xferCRC);
		AISkirmishPlayer::loadRetailData();

		initSubsystem(TheActionManager,"TheActionManager", MSGNEW("GameEngineSubsystem") ActionManager(), nullptr);
		//initSubsystem((CComObject<WebBrowser> *)TheWebBrowser,"(CComObject<WebBrowser> *)TheWebBrowser", (CComObject<WebBrowser> *)createWebBrowser(), nullptr);
		initSubsystem(TheGameStateMap,"TheGameStateMap", MSGNEW("GameEngineSubsystem") GameStateMap, nullptr );
		initSubsystem(TheGameState,"TheGameState", MSGNEW("GameEngineSubsystem") GameState, nullptr );

		RetailINIStartup::preprocessSubsystem("TheLivingWorldBuildingTemplateStore");
		CreateAHeroSystem::load();
		for (const char* name : {
			"TheScoredKillEvaAnnouncerController",
			"TheLivingWorldAutoResolveReinforcementScheduleStore",
			"TheLivingWorldAutoResolveResourceBonusScheduleStore",
			"TheLivingWorldAutoResolveSciencePurchasePointBonusScheduleStore"})
			RetailINIStartup::preprocessSubsystem(name);


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		xferCRC.close();
		TheWritableGlobalData->m_iniCRC = xferCRC.getCRC();
		DEBUG_LOG(("INI CRC is 0x%8.8X", TheGlobalData->m_iniCRC));

		TheSubsystemList->postProcessLoadAll();
		TheNameKeyGenerator->dumpIfRequested("init");
		if (INIAudit::isEnabled())
		{
			if (RetailRegistryDump::isRequested())
				RetailRegistryDump::writeRegistryDump(std::getenv(RetailRegistryDump::environmentVariable()));
			INIAudit::recordWithContext("done", "GameEngine::init", "all subsystems initialized", "", 0);
			if (!std::getenv("GENERALSX_ASSET_SMOKE") && !UiTest::isActive())
				std::_Exit(0);
			const char* object = std::getenv("GENERALSX_ASSET_SMOKE_OBJECT");
			const char* model = std::getenv("GENERALSX_ASSET_SMOKE_MODEL");
			const Bool terrain = std::getenv("GENERALSX_ASSET_SMOKE_TERRAIN") &&
				TheGlobalData->m_initialFile.isNotEmpty();
			if (terrain || (((object && *object) || (model && *model)) && TheGlobalData->m_initialFile.isEmpty()))
			{
				if (!TheDisplay || TheGlobalData->m_headless)
					std::_Exit(2);
				setQuitting(FALSE);
				TheDisplay->drawNow();
				std::_Exit(getQuitting() ? 0 : 2);
			}
		}
		if (std::getenv("GENERALSX_NAMEKEY_DUMP"))
			std::_Exit(0);
		runCrcHarnessIfRequested();

		if (TheGlobalData->m_headless && !INIAudit::isEnabled() && !UiTest::isActive() &&
			!TheGlobalData->m_buildMapCache && TheGlobalData->m_initialFile.isEmpty() &&
			TheGlobalData->m_loadSaveGame.isEmpty() && TheGlobalData->m_loadReplayGame.isEmpty() &&
			TheGlobalData->m_simulateReplays.empty())
		{
			std::fputs("Retail headless startup requires a map, save, or replay.\n", stderr);
			setQuitting(TRUE);
			return;
		}

		if (TheGlobalData->m_useFpsLimit && TheGlobalData->m_framesPerSecondLimit <= 0)
		{
			TheWritableGlobalData->m_framesPerSecondLimit = BaseFps;
		}
		if (!TheGlobalData->m_headless &&
			TheGlobalData->m_useFpsLimit && TheGlobalData->m_framesPerSecondLimit <= BaseFps)
		{
			const Int displayHz = TheDisplay ? TheDisplay->getDisplayRefreshRate() : 0;
			const Int targetFps = displayHz > 60 ? (displayHz > 240 ? 240 : displayHz) : 60;
			TheWritableGlobalData->m_framesPerSecondLimit = targetFps;
		}

		TheFramePacer->setLogicTimeScaleFps(LOGICFRAMES_PER_SECOND);
		TheFramePacer->setFramesPerSecondLimit(TheGlobalData->m_framesPerSecondLimit);
		TheFramePacer->enableLogicTimeScale(LOGICFRAMES_PER_SECOND < TheGlobalData->m_framesPerSecondLimit);
		if (TheGlobalData->m_loadSaveGame.isNotEmpty())
			RetailSkirmishProbe::configureResume();

		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_musicOn, AudioAffect_Music);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_soundsOn, AudioAffect_Sound);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_sounds3DOn, AudioAffect_Sound3D);
		TheAudio->setOn(TheGlobalData->m_audioOn && TheGlobalData->m_speechOn, AudioAffect_Speech);

		// We're not in a network game yet, so set the network singleton to nullptr.
		TheNetwork = nullptr;

		//Create a default ini file for options if it doesn't already exist.
		//OptionPreferences prefs( TRUE );

		// If we turn m_quitting to FALSE here, then we throw away any requests to quit that
		// took place during loading. :-\ - jkmcd
		// If this really needs to take place, please make sure that pressing cancel on the audio
		// load music dialog will still cause the game to quit.
		// m_quitting = FALSE;

		// initialize the MapCache
		TheMapCache = MSGNEW("GameEngineSubsystem") MapCache;
		TheMapCache->updateCache();


	#ifdef DUMP_PERF_STATS///////////////////////////////////////////////////////////////////////////
	GetPrecisionTimer(&endTime64);//////////////////////////////////////////////////////////////////
	snprintf(Buf, ARRAY_SIZE(Buf), "----------------------------------------------------------------------------After TheMapCache->updateCache = %f seconds", ((double)(endTime64-startTime64)/(double)(freq64)));
  startTime64 = endTime64;//Reset the clock ////////////////////////////////////////////////////////
	DEBUG_LOG(("%s", Buf));////////////////////////////////////////////////////////////////////////////
	#endif/////////////////////////////////////////////////////////////////////////////////////////////


		if (TheGlobalData->m_buildMapCache)
		{
			// just quit, since the map cache has already updated
			//populateMapListbox(nullptr, true, true);
			m_quitting = TRUE;
		}

		// GeneralsX @bugfix elmeriniemela 17/10/2026 Do not start the shell map during the intro.
		// The main menu is not pushed here, as in the original code. MainMenuInit() calls
		// showShellMap(TRUE), which would start the shell map (and its music and sounds)
		// while the intro movies are still playing. GameClient::update() starts the shell map
		// when the intro is done, and GameLogic::startNewGame() pushes the main menu once the
		// shell map has loaded (or Shell::showShell() does it when the shell map is off).

		// This allows us to run a map from the command line
		if (TheGlobalData->m_initialFile.isEmpty() == FALSE)
		{
			AsciiString fname = TheGlobalData->m_initialFile;
			fname.toLower();

			if (fname.endsWithNoCase(".map"))
			{
				const MapMetaData* map = TheMapCache->ensureRetailLaunchMap(TheGlobalData->m_initialFile);
				if (!map)
				{
					std::fputs("Rejected retail map path. Choose a map in the user or install Maps folder.\n", stderr);
					TheWritableGlobalData->m_initialFile.clear();
					TheWritableGlobalData->m_pendingFile.clear();
					setQuitting(TRUE);
					return;
				}
				TheWritableGlobalData->m_shellMapOn = FALSE;
				TheWritableGlobalData->m_playIntro = FALSE;
				TheWritableGlobalData->m_pendingFile = map ? map->m_fileName : TheGlobalData->m_initialFile;
				const Bool skirmish = map && map->m_isMultiplayer && map->m_numPlayers > 0;
				if (skirmish)
					startRetailFileSkirmish(*map);

				// send a message to the logic for a new game
				GameMessage *msg = TheMessageStream->appendMessage( GameMessage::MSG_NEW_GAME );
				msg->appendIntegerArgument(skirmish ? GAME_SKIRMISH : GAME_SINGLE_PLAYER);
				msg->appendIntegerArgument(DIFFICULTY_NORMAL);
				msg->appendIntegerArgument(0);
				InitRandom(0);
			}
		}

		//
		if (TheMapCache && TheGlobalData->m_shellMapOn)
		{
			AsciiString lowerName = TheGlobalData->m_shellMapName;
			lowerName.toLower();

			MapCache::const_iterator it = TheMapCache->find(lowerName);
			if (it == TheMapCache->end())
			{
				TheWritableGlobalData->m_shellMapOn = FALSE;
			}
		}

	}
	catch (ErrorCode ec)
	{
		if (INIAudit::isEnabled())
		{
			INIAudit::recordWithContext("fatal", "GameEngine::init", "error code " + std::to_string(static_cast<unsigned>(ec)), "", 0);
			std::_Exit(2);
		}
		if (ec == ERROR_INVALID_D3D)
		{
			RELEASE_CRASHLOCALIZED("ERROR:D3DFailurePrompt", "ERROR:D3DFailureMessage");
		}
	}
	catch (INIException e)
	{
		if (INIAudit::isEnabled())
		{
			INIAudit::recordWithContext("fatal", "GameEngine::init", e.mFailureMessage ? e.mFailureMessage : "INIException", "", 0);
			std::_Exit(2);
		}
		if (e.mFailureMessage)
			RELEASE_CRASH((e.mFailureMessage));
		else
			RELEASE_CRASH(("Uncaught Exception during initialization."));

	}
	catch (...)
	{
		if (INIAudit::isEnabled())
		{
			INIAudit::recordWithContext("fatal", "GameEngine::init", "uncaught exception", "", 0);
			std::_Exit(2);
		}
		RELEASE_CRASH(("Uncaught Exception during initialization."));
	}

	resetSubsystems();

	HideControlBar();
	INI::finishRetailStartupLoad();
}

/** -----------------------------------------------------------------------------------------------
	* Reset all necessary parts of the game engine to be ready to accept new game data
	*/
void GameEngine::reset()
{
	RenderThreadQuiesceScope quiesce(TheDisplay);

	WindowLayout *background = TheWindowManager ? TheWindowManager->winCreateLayout("Menus/BlankWindow.wnd") : nullptr;
	if (background && background->getFirstWindow())
	{
		background->hide(FALSE);
		background->bringForward();
		background->getFirstWindow()->winClearStatus(WIN_STATUS_IMAGE);
	}
	Bool deleteNetwork = false;
	if (TheGameLogic->isInMultiplayerGame())
		deleteNetwork = true;

	resetSubsystems();

	if (deleteNetwork)
	{
		DEBUG_ASSERTCRASH(TheNetwork, ("Deleting null TheNetwork!"));
		delete TheNetwork;
		TheNetwork = nullptr;
	}
	if(background)
	{
		background->destroyWindows();
		deleteInstance(background);
		background = nullptr;
	}
}

/// -----------------------------------------------------------------------------------------------
void GameEngine::setLuaScriptEngine(std::unique_ptr<LuaScriptEngine> engine)
{
	m_luaScriptEngine = std::move(engine);
}

LuaScriptEngine* LuaScriptEngine::active()
{
	return TheGameEngine ? TheGameEngine->luaScriptEngine() : nullptr;
}

void GameEngine::resetSubsystems()
{
	// TheSuperHackers @fix xezon 09/06/2025 Reset GameLogic first to purge all world objects early.
	// This avoids potentially catastrophic issues when objects and subsystems have cross dependencies.
	TheGameLogic->reset();

	TheSubsystemList->resetAll();
	if (TheParticleSystemManager)
		TheParticleSystemManager->restoreMapTemplates();
}

/// -----------------------------------------------------------------------------------------------
Bool GameEngine::canUpdateGameLogic(UnsignedInt logicTimeQueryFlags)
{
	// This updates the paused game status of the game logic.
	TheGameLogic->preUpdate();

	TheFramePacer->setTimeFrozen(isTimeFrozen());
	TheFramePacer->setGameHalted(isGameHalted());

	if (TheNetwork != nullptr)
	{
		return canUpdateNetworkGameLogic();
	}
	else
	{
		return canUpdateRegularGameLogic(logicTimeQueryFlags);
	}
}

/// -----------------------------------------------------------------------------------------------
Bool GameEngine::canUpdateNetworkGameLogic()
{
	DEBUG_ASSERTCRASH(TheNetwork != nullptr, ("TheNetwork is null"));

	if (TheNetwork->isFrameDataReady())
	{
		// Important: The Network is definitely no longer stalling.
		TheFramePacer->setGameHalted(false);

		return true;
	}

	return false;
}

/// -----------------------------------------------------------------------------------------------
Bool GameEngine::canUpdateRegularGameLogic(UnsignedInt logicTimeQueryFlags)
{
	const Int logicTimeScaleFps = TheFramePacer->getActualLogicTimeScaleFps(logicTimeQueryFlags);

	if (logicTimeScaleFps <= 0)
	{
		return false;
	}

	const Bool enabled = TheFramePacer->isLogicTimeScaleEnabled();
	const Int maxRenderFps = TheFramePacer->getActualFramesPerSecondLimit();

#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
	const Bool useFastMode = TheGlobalData->m_TiVOFastMode;
#else	//always allow this cheat key if we're in a replay game.
	const Bool useFastMode = TheGlobalData->m_TiVOFastMode && TheGameLogic->isInReplayGame();
#endif

	if (useFastMode || !enabled || logicTimeScaleFps >= maxRenderFps)
	{
		// Logic time scale is uncapped or larger equal Render FPS. Update straight away.
		return true;
	}
	else
	{
		// TheSuperHackers @tweak xezon 06/08/2025
		// The logic time step is now decoupled from the render update.
		const Real targetFrameTime = 1.0f / logicTimeScaleFps;
		m_logicTimeAccumulator += min(TheFramePacer->getUpdateTime(), targetFrameTime);

		if (m_logicTimeAccumulator >= targetFrameTime)
		{
			m_logicTimeAccumulator -= targetFrameTime;
			return true;
		}
	}

	return false;
}

namespace
{
PacingProbe *s_pacingProbe = nullptr;
PacingProbe::Iteration s_pacingIteration;

double pacingNowMs()
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class PacingTimer
{
public:
	PacingTimer() : m_start(s_pacingProbe != nullptr ? pacingNowMs() : 0.0) {}
	double elapsedMs() const { return s_pacingProbe != nullptr ? pacingNowMs() - m_start : 0.0; }

private:
	double m_start;
};

void beginPacingProbe()
{
	const char *value = getenv("GENERALSX_PACING_PROBE");
	if (value == nullptr || value[0] != '1')
		return;
	static PacingProbe probe;
	s_pacingProbe = &probe;
	PacingProbe::renderSamples().setEnabled(true);
	RenderStats::instance().keysEnabled.store(true, std::memory_order_relaxed);
	probe.begin(pacingNowMs() / 1000.0, SyncClock::Get_Sync_Time());
}

void beginPacingIteration()
{
	s_pacingIteration = PacingProbe::Iteration();
}

void endPacingIteration(double totalMs)
{
	s_pacingIteration.totalMs = totalMs;
	s_pacingIteration.updateTime = TheFramePacer->getUpdateTime();
	s_pacingIteration.phase = TheFramePacer->getLogicFramePhase();
	if (s_pacingProbe->record(s_pacingIteration, pacingNowMs() / 1000.0, SyncClock::Get_Sync_Time()))
	{
		s_pacingProbe->setRender(PacingProbe::renderSamples().take());
		char line[1024];
		int length = s_pacingProbe->format(line, sizeof(line));
		RenderStats &stats = RenderStats::instance();
		const double seconds = s_pacingProbe->last().wallSeconds > 0.0 ? s_pacingProbe->last().wallSeconds : 1.0;
		const unsigned long long polygons = stats.sortedPolygons.exchange(0);
		const unsigned long long sorts = stats.sortCalls.exchange(0);
		const unsigned long long rebuilds = stats.treeRebuilds.exchange(0);
		const unsigned long long pushes = stats.treePushUpdates.exchange(0);
		const unsigned long long culls = stats.treeCullPasses.exchange(0);
		const unsigned long long mirrors = stats.waterMirrors.exchange(0);
		const unsigned long long mirrorSkips = stats.waterMirrorSkips.exchange(0);
		const unsigned long long mirrorReuses = stats.waterMirrorReuses.exchange(0);
		const unsigned long long mirrorObjects = stats.mirrorObjects.exchange(0);
		const unsigned long long legacyDraws = stats.legacyDraws.exchange(0);
		const unsigned long long runDraws = stats.runDraws.exchange(0);
		const unsigned long long runCalls = stats.runCalls.exchange(0);
		const unsigned long long runMerged = stats.runMerged.exchange(0);
		const unsigned long long meshDraws = stats.meshDraws.exchange(0);
		const unsigned long long meshKeys = stats.meshKeys.exchange(0);
		const unsigned long long allocations = stats.allocations.exchange(0);
		const unsigned long long terrainNormals = stats.terrainNormals.exchange(0);
		const unsigned long long posesInline = stats.posesInline.exchange(0);
		const unsigned long long posesPrepared = stats.posesPrepared.exchange(0);
		const unsigned long long frames = std::max<unsigned long long>(stats.frames.exchange(0), 1);
		if (length > 0 && static_cast<size_t>(length) < sizeof(line))
			snprintf(line + length, sizeof(line) - length, " sortpoly=%.0f/s sorts=%.1f/s treerebuild=%.1f/s treepush=%.1f/s treecull=%.1f/s mirror=%.1f/s mirrorskip=%.1f/s mirrorreuse=%.1f/s mirrorobj=%.0f/s legacydraws=%.1f/f submitted=%.1f/f drawcalls=%.1f/f merged=%.1f/f meshdraws=%.1f/f meshkeys=%.1f/f allocs=%.1f/f normals=%.1f/f posesinline=%.1f/f posesprepared=%.1f/f",
				polygons / seconds, sorts / seconds, rebuilds / seconds, pushes / seconds, culls / seconds,
				mirrors / seconds, mirrorSkips / seconds, mirrorReuses / seconds, mirrorObjects / seconds,
				static_cast<double>(legacyDraws) / frames, static_cast<double>(runDraws) / frames, static_cast<double>(runCalls) / frames, static_cast<double>(runMerged) / frames,
				static_cast<double>(meshDraws) / frames, static_cast<double>(meshKeys) / frames, static_cast<double>(allocations) / frames,
				static_cast<double>(terrainNormals) / frames,
				static_cast<double>(posesInline) / frames, static_cast<double>(posesPrepared) / frames);
		for (size_t slot = 0; slot < stats.poseJobs.size(); ++slot)
		{
			const size_t used = strlen(line);
			snprintf(line + used, sizeof(line) - used, "%s%.1f", slot == 0 ? " posejobs=" : "/",
				static_cast<double>(stats.poseJobs[slot].exchange(0)) / frames);
		}
		const size_t used = strlen(line);
		snprintf(line + used, sizeof(line) - used, " skinvertsinline=%.0f/f skinvertsprepared=%.0f/f shadow=%.2fms gpu=%.2fms shadowinstances=%.1f/f shadowdraws=%.1f/f shadowdynamic=%llu shadowrefused=%llu",
			static_cast<double>(stats.verticesInline.exchange(0)) / frames, static_cast<double>(stats.verticesPrepared.exchange(0)) / frames,
			static_cast<double>(stats.shadowNanoseconds.exchange(0)) / 1e6 / frames,
			stats.gpuMilliseconds.load(std::memory_order_relaxed), static_cast<double>(stats.shadowInstances.exchange(0)) / frames,
			static_cast<double>(stats.shadowDraws.exchange(0)) / frames,
			static_cast<unsigned long long>(stats.shadowDynamic.exchange(0)),
			static_cast<unsigned long long>(stats.shadowRefusals.exchange(0)));
		fprintf(stderr, "%s\n", line);
		fflush(stderr);
	}
}
}

/// -----------------------------------------------------------------------------------------------
DECLARE_PERF_TIMER(GameEngine_update)

void updateRetailPauseMenu();

/** -----------------------------------------------------------------------------------------------
 * Update the game engine by updating the GameClient and GameLogic singletons.
 */
void GameEngine::update()
{
	RetailLogicBenchmark::MainFrameScope benchmarkMainFrame;
	updateRetailShellLoad();

	USE_PERF_TIMER(GameEngine_update)
	{
		{
			// VERIFY CRC needs to be in this code block.  Please to not pull TheGameLogic->update() inside this block.
			VERIFY_CRC

			/// @todo Move audio init, update, etc, into GameClient update

			{
				RT_ACCESS_PHASE_SCOPE(RTAccessPhase::PostDraw);
				TheAudio->UPDATE();
			}
			{
				RetailLogicBenchmark::ClientCpuScope benchmarkClientCpu;
				const PacingTimer drawTimer;
				TheGameClient->UPDATE();
				if (s_pacingProbe != nullptr)
					s_pacingIteration.drawMs += drawTimer.elapsedMs();
			}
			{
				RT_ACCESS_PHASE_SCOPE(RTAccessPhase::PostDraw);
				TheMessageStream->propagateMessages();
				updateRetailPauseMenu();

				if (TheNetwork != nullptr)
				{
					TheNetwork->UPDATE();
				}

			}
		}

		// TheSuperHackers @info Ignores frozen time because the script engine needs updating in the logic update regardless.
		if (canUpdateGameLogic(FramePacer::IgnoreFrozenTime))
		{
			if (TheScriptEngine && TheGameLogic)
			{
				if (TheTacticalView && !TheGameLogic->isInMultiplayerGame() && !TheGameLogic->isInReplayGame())
					TheScriptEngine->setSampledCameraPosition(TheTacticalView->getPosition());
				else
					TheScriptEngine->clearSampledCameraPosition();
			}
			if (RetailSkirmishProbe::enabled())
				RetailSkirmishProbe::checkpoint(TheGameLogic->getFrame());
			RetailTestCommands::saveCheckpoint(TheGameLogic->getFrame());
			{
				RT_ACCESS_PHASE_SCOPE(RTAccessPhase::LogicUpdate);
				const PacingTimer logicTimer;
				const UnsignedInt frameBefore = s_pacingProbe != nullptr ? TheGameLogic->getFrame() : 0;
				TheGameLogic->UPDATE();

				if (!TheFramePacer->isTimeFrozen())
				{
					TheGameClient->step();
				}
				if (s_pacingProbe != nullptr)
				{
					s_pacingIteration.logicMs += logicTimer.elapsedMs();
					s_pacingIteration.logicFrames += TheGameLogic->getFrame() - frameBefore;
				}
			}
		}
	}
}

extern HWND ApplicationHWnd;

/** -----------------------------------------------------------------------------------------------
 * The "main loop" of the game engine. It will not return until the game exits.
 */
void GameEngine::execute()
{
#if defined(RTS_DEBUG)
	DWORD startTime = timeGetTime() / 1000;
#endif

	beginPacingProbe();

	// pretty basic for now
	while( !m_quitting )
	{
		const PacingTimer iterationTimer;
		if (s_pacingProbe != nullptr)
			beginPacingIteration();

		//if (TheGlobalData->m_vTune)
		{
#ifdef PERF_TIMERS
			PerfGather::resetAll();
#endif
		}

		{

#if defined(RTS_DEBUG)
			{
				// enter only if in benchmark mode
				if (TheGlobalData->m_benchmarkTimer > 0)
				{
					DWORD currentTime = timeGetTime() / 1000;
					if (TheGlobalData->m_benchmarkTimer < currentTime - startTime)
					{
						if (TheGameLogic->isInGame())
						{
							if (TheRecorder->getMode() == RECORDERMODETYPE_RECORD)
							{
								TheRecorder->stopRecording();
							}
							TheGameLogic->clearGameData();
						}
						TheGameEngine->setQuitting(TRUE);
					}
				}
			}
#endif

			{
				try
				{
					// compute a frame
					update();
				}
				catch (INIException e)
				{
					// Release CRASH doesn't return, so don't worry about executing additional code.
					if (e.mFailureMessage)
						RELEASE_CRASH((e.mFailureMessage));
					else
						RELEASE_CRASH(("Uncaught Exception in GameEngine::update"));
				}
				catch (...)
				{
					// try to save info off
					try
					{
						if (TheRecorder && TheRecorder->getMode() == RECORDERMODETYPE_RECORD && TheRecorder->isMultiplayer())
							TheRecorder->cleanUpReplayFile();
					}
					catch (...)
					{
					}
					RELEASE_CRASH(("Uncaught Exception in GameEngine::update"));
				}
			}

			// TheFramePacer->update() sleeps here to hold the render FPS cap (RenderFpsPreset /
			// GlobalData::m_framesPerSecondLimit). Because input is serviced once per iteration of
			// this loop (SDL poll + GameClient::UPDATE message processing, above), this pacing wait
			// also throttles the input sampling rate. A low FPS cap therefore makes the mouse feel
			// laggy (hard to click moving units) even though the fixed 30 Hz simulation is unchanged.
			// See RenderFpsPreset::s_fpsValues in FrameRateLimit.cpp for the full explanation.
			if (s_pacingProbe != nullptr)
				endPacingIteration(iterationTimer.elapsedMs());
			TheFramePacer->update();

			// NOTE: TheDisplay->draw() is called via TheGameClient->UPDATE() above.
			// GameClient::update() dispatches TheDisplay->DRAW() each frame.
			// Do NOT add an extra draw() call here - it would double-present per frame.
		}

#ifdef PERF_TIMERS
		if (!m_quitting && TheGameLogic->isInGame() && !TheGameLogic->isInShellGame() && !TheGameLogic->isGamePaused())
		{
			PerfGather::dumpAll(TheGameLogic->getFrame());
			PerfGather::displayGraph(TheGameLogic->getFrame());
			PerfGather::resetAll();
		}
#endif

	}
	if (TheDisplay)
		TheDisplay->waitForDraw();
}

/** -----------------------------------------------------------------------------------------------
	* Factory for the message stream
	*/
MessageStream *GameEngine::createMessageStream()
{
	// if you change this update the tools that use the engine systems
	// like GUIEdit, it creates a message stream to run in "test" mode
	return MSGNEW("GameEngineSubsystem") MessageStream;
}

//-------------------------------------------------------------------------------------------------
FileSystem *GameEngine::createFileSystem()
{
	return MSGNEW("GameEngineSubsystem") FileSystem;
}

//-------------------------------------------------------------------------------------------------
Bool GameEngine::isMultiplayerSession()
{
	return TheRecorder->isMultiplayer();
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#define CONVERT_EXEC1	"..\\Build\\nvdxt -list buildDDS.txt -dxt5 -full -outdir Art\\Textures > buildDDS.out"

void updateTGAtoDDS()
{
	// Here's the scoop. We're going to traverse through all of the files in the Art\Textures folder
	// and determine if there are any .tga files that are newer than associated .dds files. If there
	// are, then we will re-run the compression tool on them.

	File *fp = TheLocalFileSystem->openFile("buildDDS.txt", File::WRITE | File::CREATE | File::TRUNCATE | File::TEXT);
	if (!fp) {
		return;
	}

	FilenameList files;
	TheLocalFileSystem->getFileListInDirectory("Art\\Textures\\", "", "*.tga", files, TRUE);
	FilenameList::iterator it;
	for (it = files.begin(); it != files.end(); ++it) {
		AsciiString filenameTGA = *it;
		AsciiString filenameDDS = *it;
		FileInfo infoTGA;
		TheLocalFileSystem->getFileInfo(filenameTGA, &infoTGA);

		// skip the water textures, since they need to be NOT compressed
		filenameTGA.toLower();
		if (strstr(filenameTGA.str(), "caust"))
		{
			continue;
		}
		// and the recolored stuff.
		if (strstr(filenameTGA.str(), "zhca"))
		{
			continue;
		}

		// replace tga with dds
		filenameDDS.truncateBy(3); // tga
		filenameDDS.concat("dds");

		Bool needsToBeUpdated = FALSE;
		FileInfo infoDDS;
		if (TheFileSystem->doesFileExist(filenameDDS.str())) {
			TheFileSystem->getFileInfo(filenameDDS, &infoDDS);
			if (infoTGA.timestampHigh > infoDDS.timestampHigh ||
					(infoTGA.timestampHigh == infoDDS.timestampHigh &&
					 infoTGA.timestampLow > infoDDS.timestampLow)) {
				needsToBeUpdated = TRUE;
			}
		} else {
			needsToBeUpdated = TRUE;
		}

		if (!needsToBeUpdated) {
			continue;
		}

		filenameTGA.concat("\n");
		fp->write(filenameTGA.str(), filenameTGA.getLength());
	}

	fp->close();

// TheSuperHackers @build fighter19 11/02/2026 Windows-only texture conversion
#ifdef _WIN32
	system(CONVERT_EXEC1);
#else
	// Linux: TGA to DDS conversion not needed (or handle differently)
#endif
}

//-------------------------------------------------------------------------------------------------
// System things

// If we're using the Wide character version of MessageBox, then there's no additional
// processing necessary. Please note that this is a sleazy way to get this information,
// but pending a better one, this'll have to do.
// TheSuperHackers @build fighter19 11/02/2026 MessageBox detection (Windows-only)
#ifdef _WIN32
extern const Bool TheSystemIsUnicode = (((void*) (::MessageBox)) == ((void*) (::MessageBoxW)));
#else
extern const Bool TheSystemIsUnicode = true;  // Linux: Always Unicode (UTF-8)
#endif
