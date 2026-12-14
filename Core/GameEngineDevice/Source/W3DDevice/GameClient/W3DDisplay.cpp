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

// FILE: W3DDisplay.cpp ///////////////////////////////////////////////////////
//
// W3D Implementation for the Game Display which is responsible for creating
// and maintaining the entire visual display
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

static void drawFramerateBar();

// SYSTEM INCLUDES ////////////////////////////////////////////////////////////
#include <numeric>
#include <cmath>
#include <array>
#include <string>
#include <string_view>
#include "WW3D2/hanim.h"
#include "WW3D2/RenderDevice.h"
#include "W3DDevice/GameClient/W3DLayerFrame.h"
#include "Water/RetailLiveWater.h"
#include "W3DDevice/GameClient/W3DLayerTerrainScene.h"
#include "W3DLayerInterface.h"
#include <cstdlib>
#include <cstring>
#include <optional>
#include "W3DDevice/GameClient/W3DTextureAudit.h"
#include "W3DDevice/GameClient/W3DLayerBuffers.h"
#include "W3DDevice/GameClient/W3DLayerTextures.h"
#include "W3DDevice/GameClient/W3DShaderLibrary.h"
#include "W3DDevice/GameClient/W3DLayerRenderCache.h"
#include "W3DDevice/GameClient/W3DPictureDump.h"
#include "WW3D2/renderspikelog.h"
#include "WW3D2/htree.h"
#include <stdlib.h>
#include <windows.h>
// GeneralsX @bugfix BenderAI 13/02/2026 - io.h is Windows-specific, use unistd.h on Linux
#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h> // access() for file existence checks
#include <sys/stat.h>
#include <SDL3/SDL.h> // For SDL_ShowWindow() on Linux
#endif
#include <time.h>
#include <vector>

// USER INCLUDES //////////////////////////////////////////////////////////////
#include "Common/FramePacer.h"
#include "GameClient/ClientTime.h"
#include "fixed_clock_compat.h"
#include "Common/GameEngine.h"
#include "Common/ThingFactory.h"
#include "Common/GlobalData.h"
#include "Common/Radar.h"
#include "Common/HordeFormation.h"
#include "Common/INIAudit.h"
#include "Common/BfmeAssetPath.h"
#include "WW3D2/ddsfile.h"
#include "WW3D2/fixedfunctioncapture.h"
#include "Common/MapObject.h"
#include "Common/MapReaderWriterInfo.h"
#include "Common/OptionPreferences.h"
#include "Common/PerfTimer.h"
#include "Common/FileSystem.h"
#include "Common/GameUtility.h"
#include "Common/LocalFileSystem.h"
#include "Common/Player.h"
#include "Common/PlayerList.h"
#include "GameClient/Snow.h"
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <unordered_set>
#include "WW3D2/renderspikelog.h"
#include "Common/ThingTemplate.h"
#include "Common/GameLOD.h"
#include "Common/DrawModule.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/Module/W3DFloorDraw.h"
#include "W3DDevice/GameClient/Module/W3DBuffDraw.h"
#include "W3DDevice/GameClient/Module/W3DTreeDraw.h"
#include "GameLogic/AIPathfind.h"
#include "GameLogic/Module/PhysicsUpdate.h"

#include "GameClient/Drawable.h"
#include "GameClient/GameText.h"
#include "GameClient/GraphDraw.h"
#include "GameClient/Line2D.h"
#include "GameClient/Mouse.h"
#include "GameClient/GlobalLanguage.h"
#include "GameClient/UiTest.h"
#include "GameClient/Water.h"

#include "GameNetwork/NetworkInterface.h"
#include "Common/ModelState.h"
#include "Lib/BaseType.h"
#include "W3DDevice/Common/W3DConvert.h"
#include "W3DDevice/GameClient/W3DAssetManager.h"
#include "W3DDevice/GameClient/W3DGameClient.h"
#include "W3DDevice/GameClient/W3DFileSystem.h"
#include "W3DDevice/GameClient/W3DDynamicLight.h"
#include "W3DDevice/GameClient/HeightMap.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "GameClient/TerrainVisual.h"
#include "W3DDevice/GameClient/W3DScene.h"
#include "WW3D2/dx8renderer.h"
#include "WW3D2/LoadTimeStats.h"
#include "WW3D2/SortingBufferStats.h"
#include "W3DDevice/GameClient/W3DStatusCircle.h"
#include "W3DDevice/GameClient/W3DTerrainTracks.h"
#include "W3DDevice/GameClient/RetailEffectInput.h"
#include "W3DDevice/GameClient/W3DParticleSys.h"
#include "W3DDevice/GameClient/W3DWater.h"
#include "W3DDevice/GameClient/W3DVideoBuffer.h"
#include "W3DDevice/GameClient/W3DShaderManager.h"
#include "W3DDevice/GameClient/W3DPostProcess.h"
#include "W3DDevice/GameClient/RetailTerrainShadow.h"
#include "W3DDevice/GameClient/W3DDebugDisplay.h"
#include "W3DDevice/GameClient/W3DRenderThread.h"
#include "W3DDevice/GameClient/Module/W3DModelDraw.h"
#include "W3DDevice/GameClient/W3DProjectedShadow.h"
#include "W3DDevice/GameClient/W3DVolumetricShadow.h"
#include "W3DDevice/GameClient/W3DScreenshot.h"
#include "W3DDevice/GameClient/W3DShroud.h"
#include "WWMath/wwmath.h"
#include "WWLib/registry.h"
#include "WW3D2/ww3d.h"
#include "WW3D2/Renderer.h"
#include "WW3D2/predlod.h"
#include "WW3D2/part_emt.h"
#include "WW3D2/part_ldr.h"
#include "WW3D2/dx8caps.h"
#include "WW3D2/ww3dformat.h"
#include "WW3D2/agg_def.h"
#include "WW3D2/render2dsentence.h"
#include "WW3D2/sortingrenderer.h"
#include "WW3D2/textureloader.h"
#include "WW3D2/dx8webbrowser.h"
#include "WW3D2/mesh.h"
#include "WW3D2/matinfo.h"
#include "WW3D2/hlod.h"
#include "WW3D2/lightenvironment.h"
#include "WW3D2/meshmatdesc.h"
#include "WW3D2/meshmdl.h"
#include "WW3D2/rddesc.h"
#include "WWLib/TARGA.h"

#include "GameLogic/ScriptEngine.h"		// For TheScriptEngine - jkmcd
#include "GameLogic/GameLogic.h"
#include "GameLogic/RetailLogicBenchmark.h"
#ifdef DUMP_PERF_STATS
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#endif

extern HWND ApplicationHWnd;


// DEFINE AND ENUMS ///////////////////////////////////////////////////////////

#define no_SAMPLE_DYNAMIC_LIGHT	1
#ifdef SAMPLE_DYNAMIC_LIGHT
static W3DDynamicLight * theDynamicLight = nullptr;
static Real theLightXOffset = 0.1f;
static Real theLightYOffset = 0.07f;
static Int theFlashCount = 0;
#endif

//*****************************************************************************************
//*****************************************************************************************
//**** Start Statistical Dump *************************************************************
//*****************************************************************************************

#ifdef DUMP_PERF_STATS

#include <chrono>
#include <cstdarg>
#include <ctime>

class StatDumpClass
{
public:
	StatDumpClass( const char *fname );
	~StatDumpClass();
	void dumpStats( Bool brief = FALSE, Bool flagSpikes = FALSE );

protected:
	FILE *m_fp;
};

//=============================================================================
//Open the file once at the beginning of the game -- everything appends to it.
//=============================================================================
StatDumpClass::StatDumpClass( const char *fname )
{
	char buffer[ _MAX_PATH ];
	GetModuleFileName( nullptr, buffer, sizeof( buffer ) );
	if (char *pEnd = strrchr(buffer, '\\'))
	{
		*pEnd = 0;
	}
	// TheSuperHackers @fix Caball009 03/06/2025 Don't use AsciiString here anymore because its memory allocator may not have been initialized yet.
	const std::string fullPath = std::string(buffer) + "\\" + fname;
	m_fp = fopen(fullPath.c_str(), "wt");
}

//=============================================================================
//Close the file at the end of the application
//=============================================================================
StatDumpClass::~StatDumpClass()
{
	if( m_fp )
	{
		fclose( m_fp );
	}
}

static const char *getCurrentTimeString()
{
	time_t aclock;
	time(&aclock);
	struct tm *newtime = localtime(&aclock);
	return asctime(newtime);
}

//=============================================================================
//Dump the stats
//=============================================================================


static Bool s_notFirstDump = FALSE;

void StatDumpClass::dumpStats( Bool brief, Bool flagSpikes )
{
	if( !m_fp )
	{
		return;
	}


  Bool beBrief = brief & s_notFirstDump;
  s_notFirstDump = TRUE;

	fprintf( m_fp, "----------------------------------------------------------------\n" );
	fprintf( m_fp, "Performance Statistical Dump -- Frame %d\n", TheGameLogic->getFrame() );
  if ( ! beBrief )
  {
	  //static char buf[1024];
	  fprintf( m_fp, "Time:\t%s", getCurrentTimeString() );
	  fprintf( m_fp, "Map:\t%s\n", TheGlobalData->m_mapName.str());
	  fprintf( m_fp, "Side:\t%s\n", ThePlayerList->getLocalPlayer()->getSide().str());
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }

	//FPS
	Real fps = TheDisplay->getAverageFPS();
	fprintf( m_fp, "Average FPS: %.1f (%.5f msec)\n", fps, 1000.0f / fps );
  if ( flagSpikes && fps<20.0f )
  	fprintf( m_fp, "                                                                      FPS OUT OF TOLERANCE\n" );


	//Rendering stats
	fprintf( m_fp, "Draws: %d \nSkins: %d \nSortedPolys: %d \nSkinPolys: %d\n",(Int)Debug_Statistics::Get_Draw_Calls(),
		(Int)Debug_Statistics::Get_DX8_Skin_Renders(),
		(Int)Debug_Statistics::Get_Sorting_Polygons(), (Int)Debug_Statistics::Get_DX8_Skin_Polygons());

	Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();

  if ( flagSpikes )
  {
    if ( Debug_Statistics::Get_Draw_Calls()>2000 )
  	  fprintf( m_fp, "                                                                      DRAWS OUT OF TOLERANCE(2000)\n" );
    if ( Debug_Statistics::Get_Sorting_Polygons() > (onScreenParticleCount*2) + 300 )
  	  fprintf( m_fp, "                                                                      NON-PARTICLE-SORTS OUT OF TOLERANCE(300)\n" );
    if ( Debug_Statistics::Get_DX8_Skin_Renders()>100 )
  	  fprintf( m_fp, "                                                                      SKINS OUT OF TOLERANCE(100)\n" );
  }


	//Object stats
	UnsignedInt objCount = TheGameLogic->getObjectCount();
	UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();
	fprintf( m_fp, "Objects: %d in world (%d onscreen)\n", objCount, objScreenCount );
  if ( flagSpikes && objCount > 800 )
  	fprintf( m_fp, "                                                                      OBJS OUT OF TOLERANCE(800)\n" );

	//AI stats
	UnsignedInt numAI, numMoving, numAttacking, numWaitingForPath, overallFailedPathfinds;
	TheGameLogic->getAIMetricsStatistics( &numAI, &numMoving, &numAttacking, &numWaitingForPath, &overallFailedPathfinds );
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "AI Statistics:\n" );
	fprintf( m_fp, "  Total AI Objects: %d\n", numAI );
	fprintf( m_fp, "    -moving: %d\n", numMoving );
	fprintf( m_fp, "    -attacking: %d\n", numAttacking );
	fprintf( m_fp, "    -waiting for path: %d\n", numWaitingForPath );
	fprintf( m_fp, "  Total failed pathfinds: %d\n", overallFailedPathfinds );
  if ( flagSpikes && overallFailedPathfinds > 0 )
  	fprintf( m_fp, "                                                                      FAILEDPATHFINDS OUT OF TOLERANCE(0)\n" );
	fprintf( m_fp, "\n" );

	// Script stats
	Real timeLastFrame, slowScript1, slowScript2;
	AsciiString slowScripts = TheScriptEngine->getStats(&timeLastFrame, &slowScript1, &slowScript2);
	fprintf( m_fp, "\n" );
	fprintf( m_fp, "Script Engine Statistics:\n" );
	fprintf( m_fp, "  Total time last frame: %.5f msec\n", timeLastFrame*1000 );
	fprintf( m_fp, "    -Slowest 2 scripts      %s\n", slowScripts.str() );
	fprintf( m_fp, "    -Slowest 2 script times %.5f msec, %.5f msec \n", slowScript1*1000, slowScript2*1000 );
  if ( flagSpikes && slowScript1*1000 > 0.2f || slowScript2*1000 > 0.2f )
  	fprintf( m_fp, "                                                                      SLOW SCRIPT OUT OF TOLERANCE(0.2)\n" );
	fprintf( m_fp, "\n" );



	//PartitionMgr stats
	double gcoTimeThisFrameTotal, gcoTimeThisFrameAvg;
	ThePartitionManager->getPMStats(gcoTimeThisFrameTotal, gcoTimeThisFrameAvg);
	fprintf(m_fp, "Partition Manager Statistics:\n");
	fprintf(m_fp, "  Total time for object scans this frame is %.5f msec\n", gcoTimeThisFrameTotal);
	fprintf(m_fp, "  Avg time per object scan this frame is %.5f msec\n", gcoTimeThisFrameAvg);
	fprintf( m_fp, "\n" );

	// setup texture stats
	Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

	fprintf( m_fp, "Video Statistics:\n" );
	//Particle system stats
	fprintf( m_fp, "  Particle Systems: %d\n", TheParticleSystemManager->getParticleSystemCount() );
	Int totalParticles = TheParticleSystemManager->getParticleCount();
	fprintf( m_fp, "  Particles: %d in world (%d onscreen)\n", totalParticles, onScreenParticleCount );

  if ( flagSpikes && totalParticles > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      PARTICLES OUT OF TOLERANCE(CAP-10)\n" );
  if ( flagSpikes && onScreenParticleCount > TheGlobalData->m_maxParticleCount - 10 )
  	fprintf( m_fp, "                                                                      ON_SCREEN_PARTICLES OUT OF TOLERANCE(CAP-10)\n" );


	// polygons this frame
	Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();
	Int polyPerSecond = (Int)(polyPerFrame * fps);
	fprintf( m_fp, "  Polygons: %d per frame (%d per second)\n", polyPerFrame, polyPerSecond );

	// vertices this frame
	fprintf( m_fp, "  Vertices: %d\n", Debug_Statistics::Get_DX8_Vertices() );

	//
	// I'm adjusting the texture memory usage counter by subtracting
	// out the terrain alpha texture (since it's really == terrain texture).
	//
	fprintf( m_fp, "  Video RAM: %d\n", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );

	// terrain stats
	fprintf( m_fp, "  3-Way Blends: %d/%d, \n Shoreline Blends: %d/%d\n", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),TheTerrainRenderObject->getNumExtraBlendTiles(FALSE), TheTerrainRenderObject->getNumShoreLineTiles(TRUE),TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
  if ( flagSpikes && TheTerrainRenderObject->getNumExtraBlendTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      3-WAYS OUT OF TOLERANCE(2000)\n" );
  if ( flagSpikes && TheTerrainRenderObject->getNumShoreLineTiles(TRUE) > 2000 )
  	fprintf( m_fp, "                                                                      SHORELINES OUT OF TOLERANCE(2000)\n" );

	fprintf( m_fp, "\n" );

#if defined(RTS_DEBUG)
  if ( ! beBrief )
  {
    TheAudio->audioDebugDisplay( nullptr, nullptr, m_fp );
	  fprintf( m_fp, "\n" );
  }
#endif

#ifdef MEMORYPOOL_DEBUG
	//Report memory usage.
	TheMemoryPoolFactory->debugMemoryReport( REPORT_FACTORYINFO | REPORT_POOLINFO, 0, 0, m_fp );
#else
	fprintf( m_fp, "Memory Report -- unavailable \n(build doesn't have MEMORYPOOL_DEBUG defined)\n" );
#endif
	fprintf( m_fp, "\n" );

	fprintf( m_fp, "%s", TheSubsystemList->dumpTimesForAll().str());

  if ( ! beBrief )
  {
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
	  fprintf( m_fp, "END -- Frame %d\n", TheGameLogic->getFrame() );
	  fprintf( m_fp, "----------------------------------------------------------------\n" );
  }
	fprintf( m_fp, "\n\n" );
	fflush(m_fp);
}

StatDumpClass TheStatDump("StatisticsDump.txt");

#endif //DUMP_PERF_STATS

//*****************************************************************************************
//**** End Statistical Dump ***************************************************************
//*****************************************************************************************
//*****************************************************************************************



///////////////////////////////////////////////////////////////////////////////
// DEFINITIONS ////////////////////////////////////////////////////////////////
///////////////////////////////////////////////////////////////////////////////

//=============================================================================
RTS3DScene *W3DDisplay::m_3DScene = nullptr;
static StaticGameLODLevel retailAutomaticLOD = STATIC_GAME_LOD_UNKNOWN;
static Bool retailAutomaticVolumeShadows = FALSE;

Bool W3DDisplay::useVolumeShadows()
{
	if (retailAutomaticLOD != STATIC_GAME_LOD_UNKNOWN &&
		TheGameLODManager && TheGameLODManager->getStaticLODLevel() == retailAutomaticLOD)
		return retailAutomaticVolumeShadows;
	return TheGlobalData->m_useShadowVolumes;
}
RTS2DScene *W3DDisplay::m_2DScene = nullptr;
RTS3DInterfaceScene *W3DDisplay::m_3DInterfaceScene = nullptr;
W3DAssetManager *W3DDisplay::m_assetManager = nullptr;

static void writeAssetCacheStats(FILE *fp)
{
	if (W3DDisplay::m_assetManager != nullptr)
		W3DDisplay::m_assetManager->Write_Cache_Stats(fp);
}

//=============================================================================
	// note, can't use the ones from PerfTimer.h 'cuz they are currently
	// only valid when "-vtune" is used... (srj)
// GeneralsX @build BenderAI 13/02/2026 Add platform-specific performance counter wrappers
inline Int64 getPerformanceCounter()
{
	Int64 tmp;
#ifdef _WIN32
	QueryPerformanceCounter((LARGE_INTEGER*)&tmp);
#else
	// Linux: Use time_compat.h wrapper which calls clock_gettime(CLOCK_MONOTONIC)
	QueryPerformanceCounter(&tmp);
#endif
	return tmp;
}

inline Int64 getPerformanceCounterFrequency()
{
	Int64 tmp;
#ifdef _WIN32
	QueryPerformanceFrequency((LARGE_INTEGER*)&tmp);
#else
	// Linux: Use time_compat.h wrapper which returns 10 million (100-nanosecond intervals)
	QueryPerformanceFrequency(&tmp);
#endif
	return tmp;
}

// W3DDisplay::W3DDisplay =====================================================
/** */
//=============================================================================
W3DDisplay::W3DDisplay()
{
	Int i;

	m_initialized = false;
	m_assetManager = nullptr;
	m_3DScene = nullptr;
	m_2DScene = nullptr;
	m_3DInterfaceScene = nullptr;
	m_averageFPS = TheGlobalData->m_framesPerSecondLimit;
#if defined(RTS_DEBUG)
	m_timerAtCumuFPSStart = 0;
#endif
	for (i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
		m_myLight[i] = nullptr;
	m_2DRender = nullptr;
	m_isClippedEnabled = FALSE;
	m_clipRegion.lo.x = 0;
	m_clipRegion.lo.y = 0;
	m_clipRegion.hi.x = 0;
	m_clipRegion.hi.y = 0;

	for (i = 0; i < DisplayStringCount; i++)
		m_displayStrings[i] = nullptr;

	m_batchTexture = nullptr;
	m_batchMode = DRAW_IMAGE_ALPHA;
	m_batchGrayscale = FALSE;
	m_batchNeedsInit = FALSE;
}

// W3DDisplay::~W3DDisplay ====================================================
/** */
#ifdef SAGE_USE_SDL3
namespace
{
std::filesystem::path Pipeline_List_Path()
{
	const char *off = std::getenv("GENERALSX_PIPELINE_LIST_OFF");
	if (off && *off && *off != '0')
		return {};
	if (!TheGlobalData || TheGlobalData->getPath_UserData().isEmpty())
		return {};
	return std::filesystem::path(TheGlobalData->getPath_UserData().str()) / W3DShaderLibrary::Folder_Name / "pipelines.list";
}
}

void W3DDisplay::Load_Pipeline_List()
{
	const auto path = Pipeline_List_Path();
	const W3DLayerRenderCache *cache = m_layerFrame ? m_layerFrame->Render_Cache() : nullptr;
	auto *library = W3DShaderLibrary::Get();
	if (path.empty() || !cache || !library)
		return;
	const W3DPipelineListLoad load = cache->Load_List(path, *library);
	std::fprintf(stderr, "PIPELINE_LIST loaded=%zu warmed=%zu unresolved=%zu refused=%zu ms=%.1f%s%s\n", load.loaded,
		load.warm.created + load.warm.present, load.warm.unresolved, load.warm.failed, load.ms, load.error.empty() ? "" : " error=",
		load.error.c_str());
}

void W3DDisplay::Save_Pipeline_List()
{
	const auto path = Pipeline_List_Path();
	const W3DLayerRenderCache *cache = m_layerFrame ? m_layerFrame->Render_Cache() : nullptr;
	if (path.empty() || !cache)
		return;
	std::size_t saved = 0;
	std::string error;
	const bool ok = cache->Save_List(path, saved, error);
	std::fprintf(stderr, "PIPELINE_LIST saved=%zu unrecorded=%zu%s%s\n", ok ? saved : 0, cache->Pipeline_Stats().unrecorded,
		ok ? "" : " error=", error.c_str());
}
#endif

//=============================================================================
W3DDisplay::~W3DDisplay()
{
	if (m_renderThread)
	{
		m_renderThread->stop();
		m_renderThread.reset();
	}
	RefCountClass::Drain_Deferred_Deletes();
	DX8Wrapper::Flush_Deferred_Resource_Releases();
	clearPrepared2D();
#ifdef SAGE_USE_SDL3
	if (m_layerCursorHidden)
		SDL_ShowCursor();
#endif
	Save_Pipeline_List();
	W3DShaderLibrary::Close();
	m_layerWater.reset();
	m_layerFrame.reset();
	W3DBuffDraw::reset();

	// get rid of the debug display
	delete m_debugDisplay;
	m_debugDisplay = nullptr;
	m_nativeDebugDisplay = nullptr;

	// delete the display strings
	for (int i = 0; i < DisplayStringCount; i++)
		TheDisplayStringManager->freeDisplayString(m_displayStrings[i]);

	// TheSuperHackers @fix Mauller/Tomsons26 28/04/2025 Free benchmark display string
	if( m_benchmarkDisplayString ) {
		TheDisplayStringManager->freeDisplayString(m_benchmarkDisplayString);
	}
	if (m_cinematicDisplayString)
	{
		TheDisplayStringManager->freeDisplayString(m_cinematicDisplayString);
		m_cinematicDisplayString = nullptr;
	}

	// delete 2D renderer
	if( m_2DRender )
	{

		m_2DRender->Reset();
		delete m_2DRender;
		m_2DRender = nullptr;

	}

	//
	// delete all our views now since they are W3D views and we need to
	// free them BEFORE we shutdown W3D
	//
	Display::deleteViews();

	REF_PTR_RELEASE( m_3DScene );
	REF_PTR_RELEASE( m_2DScene );
	REF_PTR_RELEASE( m_3DInterfaceScene );
	for (Int j=0; j<LightEnvironmentClass::MAX_LIGHTS; j++)
		REF_PTR_RELEASE( m_myLight[j] );

	PredictiveLODOptimizerClass::Free();

	// shutdown
	Debug_Statistics::Shutdown_Statistics();
	if (!TheGlobalData->m_headless)
	{
		if (TheW3DPostProcess)
		{
			delete TheW3DPostProcess;
			TheW3DPostProcess = nullptr;
		}
		delete TheRetailTerrainShadow;
		TheRetailTerrainShadow = nullptr;
		W3DShaderManager::shutdown();
	}
	m_assetManager->Free_Assets();
	delete m_assetManager;
	if (!TheGlobalData->m_headless)
		WW3D::Shutdown();
	WWMath::Shutdown();
	if (!TheGlobalData->m_headless)
		DX8WebBrowser::Shutdown();
	delete TheW3DFileSystem;
	TheW3DFileSystem = nullptr;

}

// TheSuperHackers @tweak valeronm 20/03/2025 No longer filters resolutions by a 4:3 aspect ratio.
inline Bool isResolutionSupported(const ResolutionDescClass &res)
{
	static const Int minBitDepth = 24;

	return res.Width >= DEFAULT_DISPLAY_WIDTH && res.BitDepth >= minBitDepth;
}

// SDL3 display size providers for DX8Wrapper pillarbox (registered at init)
#ifdef SAGE_USE_SDL3
static bool SDL3_GetNativeDisplaySize(int& outW, int& outH, float& outDensity)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return false;
	SDL_DisplayID displayId = SDL_GetDisplayForWindow(TheSDL3Window);
	const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displayId);
	if (!mode || mode->w <= 0 || mode->h <= 0) return false;
	outDensity = mode->pixel_density > 0 ? mode->pixel_density : 1.0f;
	outW = (int)(mode->w * outDensity);
	outH = (int)(mode->h * outDensity);
	return true;
}

static bool SDL3_GetWindowSizeInPixels(int& outW, int& outH, float& outDensity)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return false;
	int logW = 0, logH = 0, physW = 0, physH = 0;
	SDL_GetWindowSize(TheSDL3Window, &logW, &logH);
	SDL_GetWindowSizeInPixels(TheSDL3Window, &physW, &physH);
	if (physW <= 0 || physH <= 0) return false;
	outW = physW;
	outH = physH;
	outDensity = (logW > 0) ? (float)physW / (float)logW : 1.0f;
	return true;
}

static void Require_Hidden_Windows(const char *stage)
{
	if (!TextureAudit::Hidden())
		return;
	extern SDL_Window* TheSDL3Window;
	const bool mainHidden = TheSDL3Window != nullptr && (SDL_GetWindowFlags(TheSDL3Window) & SDL_WINDOW_HIDDEN) != 0;
	TextureAudit::Require_Hidden(stage, TheGlobalData->m_renderBackend == RENDER_BACKEND_METAL, TheGlobalData->m_windowed,
		TheGlobalData->m_audioOn, mainHidden, true);
}

static void SDL3_ClampFullscreenBackbuffer(int gameW, int gameH, int& targetW, int& targetH)
{
	if (gameW <= 0 || gameH <= 0 || targetW <= gameW || targetH <= gameH)
		return;
	const double scaleX = static_cast<double>(gameW) / static_cast<double>(targetW);
	const double scaleY = static_cast<double>(gameH) / static_cast<double>(targetH);
	const double scale = scaleX > scaleY ? scaleX : scaleY;
	const int clampedW = static_cast<int>(targetW * scale + 0.5);
	const int clampedH = static_cast<int>(targetH * scale + 0.5);
	targetW = clampedW > gameW ? clampedW : gameW;
	targetH = clampedH > gameH ? clampedH : gameH;
}

static void SDL3_ClampFullscreenGameResolution(UnsignedInt& xres, UnsignedInt& yres)
{
	if (xres == 0 || yres == 0 || TextureAudit::Hidden())
		return;
	int maxW = 0;
	int maxH = 0;
	float density = 1.0f;
	extern SDL_Window* TheSDL3Window;
	const bool fullscreenWindow = TheSDL3Window && (SDL_GetWindowFlags(TheSDL3Window) & SDL_WINDOW_FULLSCREEN) != 0;
	const bool known = fullscreenWindow ? SDL3_GetWindowSizeInPixels(maxW, maxH, density) : SDL3_GetNativeDisplaySize(maxW, maxH, density);
	if (!known || maxW <= 0 || maxH <= 0)
		return;
	if (static_cast<int>(xres) <= maxW && static_cast<int>(yres) <= maxH)
		return;
	const double scaleX = static_cast<double>(maxW) / static_cast<double>(xres);
	const double scaleY = static_cast<double>(maxH) / static_cast<double>(yres);
	const double scale = scaleX < scaleY ? scaleX : scaleY;
	int clampedW = static_cast<int>(static_cast<double>(xres) * scale + 0.5);
	int clampedH = static_cast<int>(static_cast<double>(yres) * scale + 0.5);
	if (clampedW > maxW)
		clampedW = maxW;
	if (clampedH > maxH)
		clampedH = maxH;
	if (clampedW < 1)
		clampedW = 1;
	if (clampedH < 1)
		clampedH = 1;
	xres = static_cast<UnsignedInt>(clampedW);
	yres = static_cast<UnsignedInt>(clampedH);
}

static void SDL3_EnsureNativeFullscreen(SDL_Window* window)
{
	if (!window || TextureAudit::Hidden()) return;

	for (int attempt = 0; attempt < 3; ++attempt) {
		SDL_PumpEvents();
		if ((SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0) {
			break;
		}
		if (!SDL_SetWindowFullscreen(window, true)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(retry) failed: %s\n", SDL_GetError());
			break;
		}
	}

	SDL_RaiseWindow(window);
}

// GeneralsX @bugfix Claude 11/08/2026 Re-center the window after a resolution change. SDL keeps the
// window's top-left anchor across SDL_SetWindowSize(), so growing from the 1024x768 bootstrap size to
// the configured resolution expanded the window down and to the right, pushing it partly off-screen.
// Center on the window's current display, clamped to the usable bounds so it stays clear of the macOS
// menu bar / Linux panels.
//
// width/height MUST be logical points, not physical pixels — SDL_GetDisplayUsableBounds() reports
// logical coordinates, so mixing units here places the window by a factor of the display density.
static void SDL3_CenterWindowOnCurrentDisplay(SDL_Window* window, Int width, Int height)
{
	if (!window) return;

	const SDL_DisplayID displayId = SDL_GetDisplayForWindow(window);
	SDL_Rect usable{};
	if (displayId == 0 || !SDL_GetDisplayUsableBounds(displayId, &usable)) {
		fprintf(stderr, "WARNING: cannot resolve usable bounds for window display: %s\n", SDL_GetError());
		return;
	}

	Int x = usable.x + (usable.w - width) / 2;
	Int y = usable.y + (usable.h - height) / 2;

	// A window larger than the usable area must still anchor to that area's top-left corner, otherwise
	// the title bar ends up off-screen and the user cannot drag the window back into view.
	if (x < usable.x) x = usable.x;
	if (y < usable.y) y = usable.y;

	if (!SDL_SetWindowPosition(window, x, y)) {
		fprintf(stderr, "WARNING: SDL_SetWindowPosition(%d,%d) failed: %s\n", x, y, SDL_GetError());
	}
}

// GeneralsX @bugfix GitHub Copilot 27/04/2026 Apply SDL3 window sizing/fullscreen only after the final render resolution is known.
static void SDL3_ApplyWindowModeForRenderConfig(Bool windowed, Int renderWidth, Int renderHeight)
{
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window) return;

	if (!windowed) {
		if (!SDL_SetWindowFullscreen(TheSDL3Window, false)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(false) failed: %s\n", SDL_GetError());
		}

		SDL_DisplayID displayId = SDL_GetDisplayForWindow(TheSDL3Window);
		const SDL_DisplayMode* mode = SDL_GetCurrentDisplayMode(displayId);
		if (mode) {
			// GeneralsX @bugfix MrMeeseeks 02/07/2026 Pass nullptr to request Desktop Fullscreen (Spaces) instead of Exclusive mode.
			if (!SDL_SetWindowFullscreenMode(TheSDL3Window, nullptr)) {
				fprintf(stderr, "WARNING: SDL_SetWindowFullscreenMode(nullptr) failed: %s\n", SDL_GetError());
			}
		}
		else {
			fprintf(stderr, "WARNING: SDL_GetCurrentDisplayMode failed for fullscreen transition\n");
		}
	}
	else {
		// GeneralsX @bugfix Claude 11/08/2026 Convert the render resolution to logical points before
		// sizing the window. renderWidth/Height are PHYSICAL pixels — buildFilteredResolutions() clamps
		// against SDL3_GetNativeDisplaySize(), which returns mode->w * pixel_density — but
		// SDL_SetWindowSize() takes LOGICAL points. On a 2x Retina display that made the window twice as
		// wide as intended (a 3840px render size produced a 7680px-wide window), which spilled across
		// onto the adjacent monitor and dragged the whole window there, since SDL resolves a window's
		// display by its center point.
		//
		// Derive the ratio from the window itself rather than the display's pixel_density: the drawable
		// is only scaled when the window carries SDL_WINDOW_HIGH_PIXEL_DENSITY (set on macOS only), so
		// this correctly collapses to 1.0 elsewhere and leaves non-HiDPI platforms untouched.
		Int logicalWidth = renderWidth;
		Int logicalHeight = renderHeight;
		{
			int logW = 0, logH = 0, pixW = 0, pixH = 0;
			SDL_GetWindowSize(TheSDL3Window, &logW, &logH);
			SDL_GetWindowSizeInPixels(TheSDL3Window, &pixW, &pixH);
			if (logW > 0 && logH > 0 && pixW > 0 && pixH > 0) {
				const Real scaleX = (Real)pixW / (Real)logW;
				const Real scaleY = (Real)pixH / (Real)logH;
				if (scaleX > 0.0f) logicalWidth = (Int)(renderWidth / scaleX);
				if (scaleY > 0.0f) logicalHeight = (Int)(renderHeight / scaleY);
			}
		}

		if (!SDL_SetWindowSize(TheSDL3Window, logicalWidth, logicalHeight)) {
			fprintf(stderr, "WARNING: SDL_SetWindowSize(%d,%d) failed: %s\n", logicalWidth, logicalHeight, SDL_GetError());
		}
		SDL3_CenterWindowOnCurrentDisplay(TheSDL3Window, logicalWidth, logicalHeight);
	}

	if (!windowed) {
		if (!SDL_SetWindowFullscreen(TheSDL3Window, true)) {
			fprintf(stderr, "WARNING: SDL_SetWindowFullscreen(true) failed: %s\n", SDL_GetError());
		}
		SDL3_EnsureNativeFullscreen(TheSDL3Window);
	}
}
#endif

// Filtered resolution cache — built once, clamps widths to 4:3..16:9 and deduplicates.
struct FilteredRes { Int w, h, bits; };
static std::vector<FilteredRes> s_filteredResolutions;
static bool s_filteredDirty = true;

static void buildFilteredResolutions()
{
	s_filteredResolutions.clear();
	const RenderDeviceDescClass &devDesc = WW3D::Get_Render_Device_Desc(0);
	const DynamicVectorClass<ResolutionDescClass> &resolutions = devDesc.Enumerate_Resolutions();

	int nativeW = 0, nativeH = 0;
	float density = 1.0f;
	DX8Wrapper::GetNativeDisplaySize(nativeW, nativeH, density);

	for (int i = 0; i < resolutions.Count(); i++) {
		if (!isResolutionSupported(resolutions[i])) continue;
		Int w = resolutions[i].Width;
		Int h = resolutions[i].Height;
		Int bits = resolutions[i].BitDepth;
		if (nativeH > 0 && h > nativeH) continue;
		Int minW = h * 4 / 3;
		Int maxW = h * 16 / 9;
		if (w < minW) w = minW;
		if (w > maxW) w = maxW;
		bool duplicate = false;
		for (const auto& e : s_filteredResolutions) {
			if (e.w == w && e.h == h && e.bits == bits) { duplicate = true; break; }
		}
		if (!duplicate) s_filteredResolutions.push_back({w, h, bits});
	}
	s_filteredDirty = false;
}

Int W3DDisplay::getDisplayModeCount()
{
	if (s_filteredDirty) buildFilteredResolutions();
	return (Int)s_filteredResolutions.size();
}

void W3DDisplay::getDisplayModeDescription(Int modeIndex, Int *xres, Int *yres, Int *bitDepth)
{
	if (s_filteredDirty) buildFilteredResolutions();
	if (modeIndex >= 0 && modeIndex < (Int)s_filteredResolutions.size()) {
		*xres = s_filteredResolutions[modeIndex].w;
		*yres = s_filteredResolutions[modeIndex].h;
		*bitDepth = s_filteredResolutions[modeIndex].bits;
	}
}

void W3DDisplay::setGamma(Real gamma, Real bright, Real contrast, Bool calibrate)
{
	if (m_windowed)
		return;	//we don't allow gamma to change in window because it would affect desktop.

	Renderer::Set_Gamma(gamma,bright,contrast,calibrate, false);
	if (m_layerFrame)
		m_layerFrame->Set_Gamma(gamma, bright, contrast);
}

/** Set resolution of display */
//=============================================================================
Bool W3DDisplay::setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed )
{
	return applyDisplayMode( xres, yres, bitdepth, windowed, TRUE );
}

Bool W3DDisplay::setRenderSize( UnsignedInt xres, UnsignedInt yres )
{
	return applyDisplayMode( xres, yres, getBitDepth(), getWindowed(), FALSE );
}

Bool W3DDisplay::resizeWindow( UnsignedInt pixelWidth, UnsignedInt pixelHeight )
{
#ifdef SAGE_USE_SDL3
	if (!getWindowed())
		return FALSE;
	SDL3_ApplyWindowModeForRenderConfig(TRUE, pixelWidth, pixelHeight);
	return TRUE;
#else
	return FALSE;
#endif
}

Bool W3DDisplay::applyDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed, Bool sizeWindow )
{
	const UnsignedInt oldWidth = getWidth();
	const UnsignedInt oldHeight = getHeight();
	const UnsignedInt oldBitDepth = getBitDepth();
	const Bool oldWindowed = getWindowed();

	#ifdef SAGE_USE_SDL3
	if (!windowed)
		SDL3_ClampFullscreenGameResolution(xres, yres);
	#endif

	if (WW3D_ERROR_OK == WW3D::Set_Device_Resolution(xres,yres,bitdepth,windowed,true))
	{
		#ifdef SAGE_USE_SDL3
		if (sizeWindow)
			SDL3_ApplyWindowModeForRenderConfig(windowed, xres, yres);
		#endif
		Render2DClass::Set_Screen_Resolution(RectClass(0, 0, xres, yres));
		Display::setDisplayMode(xres, yres, bitdepth, windowed);

		// TheSuperHackers @tweak Font point sizes are scaled from the resolution, so every glyph
		// cached for the old resolution is now dead weight. Discard the current glyphs and start
		// with a clean slate.
		WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();

		return TRUE;
	}

	//set back to the original mode.
	WW3D::Set_Device_Resolution(oldWidth, oldHeight, oldBitDepth, oldWindowed, true);
	Render2DClass::Set_Screen_Resolution(RectClass(0, 0, oldWidth, oldHeight));
	Display::setDisplayMode(oldWidth, oldHeight, oldBitDepth, oldWindowed);
	return FALSE;	//did not change to a new mode.
}

Bool W3DDisplay::getViewportRect( Int& x, Int& y, Int& width, Int& height ) const
{
	return DX8Wrapper::Pillarbox_Get_Rect(x, y, width, height) ? TRUE : FALSE;
}

/** Set width of display */
//=============================================================================
void W3DDisplay::setWidth( UnsignedInt width )
{

	// extending functionality
	Display::setWidth( width );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}

// W3DDisplay::setHeight ======================================================
/** Set height of display */
//=============================================================================
void W3DDisplay::setHeight( UnsignedInt height )
{

	// extending functionality
	Display::setHeight( height );

	// our 2D renderer will use mapping coords to make (0,0) the upper left
	// of the screen with (width,height) at the lower right
	m_2DRender->Set_Coordinate_Range( RectClass( 0, 0, getWidth(), getHeight() ) );

}

void W3DDisplay::onBeginBatch()
{
	m_batchTexture = nullptr;
	m_batchMode = DRAW_IMAGE_ALPHA;
	m_batchGrayscale = FALSE;
	m_batchNeedsInit = TRUE;

	if (m_2DRender)
	{
		m_2DRender->Reset();
	}
}

void W3DDisplay::onEndBatch()
{
	REF_PTR_RELEASE(m_batchTexture);
}

void W3DDisplay::onFlush()
{
	if (m_2DRender && !m_batchNeedsInit)
	{
		m_2DRender->Render();
		m_2DRender->Reset();
		m_batchNeedsInit = TRUE;
	}
}

void W3DDisplay::setup2DRenderState(TextureClass *tex, DrawImageMode mode, Bool grayscale)
{
	if (m_isBatching)
	{
		if (!m_batchNeedsInit && m_batchTexture == tex && m_batchMode == mode && m_batchGrayscale == grayscale)
		{
			m_2DRender->Flush_If_Needed(300);
			return;
		}

		onFlush();

		if (tex != m_batchTexture)
		{
			if (tex)
			{
				tex->Add_Ref();
			}
			if (m_batchTexture)
			{
				m_batchTexture->Release_Ref();
			}

			m_batchTexture = tex;
		}

		m_batchMode = mode;
		m_batchGrayscale = grayscale;
		m_batchNeedsInit = FALSE;
	}
	else if (m_2DRender)
	{
		m_2DRender->Reset();
	}

	if (m_2DRender)
	{
		if (tex)
		{
			m_2DRender->Enable_Texturing(TRUE);
			m_2DRender->Set_Texture(tex);
		}
		else
		{
			m_2DRender->Enable_Texturing(FALSE);
		}

		switch (mode)
		{
			default:
			case DRAW_IMAGE_ALPHA:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(TRUE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
			case DRAW_IMAGE_GRAYSCALE:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(TRUE);
				m_2DRender->Enable_Grayscale(TRUE);
				break;
			case DRAW_IMAGE_ADDITIVE:
				m_2DRender->Enable_Additive(TRUE);
				m_2DRender->Enable_Alpha(FALSE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
			case DRAW_IMAGE_SOLID:
				m_2DRender->Enable_Additive(FALSE);
				m_2DRender->Enable_Alpha(FALSE);
				m_2DRender->Enable_Grayscale(grayscale);
				break;
			case DRAW_IMAGE_MULTIPLY:
				m_2DRender->Enable_Grayscale(FALSE);
				m_2DRender->Get_Shader()->Set_Src_Blend_Func(ShaderClass::SRCBLEND_ZERO);
				m_2DRender->Get_Shader()->Set_Dst_Blend_Func(ShaderClass::DSTBLEND_SRC_COLOR);
				break;
		}
	}
}

// W3DDisplay::initAssets =====================================================
/** */
//=============================================================================
void W3DDisplay::initAssets()
{

}

// W3DDisplay::init3DScene ====================================================
/** */
//=============================================================================
void W3DDisplay::init3DScene()
{

}

// W3DDisplay::init2DScene ====================================================
/** This is the 2D scene, you can use it to draw on a 2D plane over the
	* 3D background */
//=============================================================================
void W3DDisplay::init2DScene()
{

}

// W3DDisplay::init ===========================================================
/** Initialize or re-initialize the W3D display system.  Here we need to
  * create our window, and get our 3D hardware setup and online */
//=============================================================================
void W3DDisplay::init()
{

	//
	// call our base class init, this method should be able to handle re-entry
	// with its own logic
	//
	Display::init();

	// handle re-entry for ourselves
	if( m_initialized )
	{

		/// @todo W3DDisplay needs RE-init logic!
		return;

	}
	if (std::getenv("GENERALSX_TEST_LATE_TEXTURE_INIT") != nullptr)
	{
		std::fprintf(stderr, "TEST late-texture-init enabled\n");
		std::fflush(stderr);
	}
	TheW3DFileSystem = NEW W3DFileSystem;

	// init the Westwood math library
	WWMath::Init();

	if (!TheGlobalData->m_headless)
	{

		// create our 3D interface scene
		m_3DInterfaceScene = NEW_REF( RTS3DInterfaceScene, () );
		m_3DInterfaceScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

		// create our 2D scene
		m_2DScene = NEW_REF( RTS2DScene, () );
		m_2DScene->Set_Ambient_Light( Vector3( 1, 1, 1 ) );

		// create our 3D scene
		m_3DScene =NEW_REF( RTS3DScene, () );
	#if defined(RTS_DEBUG)
		if( TheGlobalData->m_wireframe )
			m_3DScene->Set_Polygon_Mode( SceneClass::LINE );
	#endif
	//============================================================================
		// m_myLight = NEW_REF
	//============================================================================
		Int lindex;
		for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++)
		{	m_myLight[lindex] = NEW_REF( LightClass, (LightClass::DIRECTIONAL) );
		}

		setTimeOfDay( TheGlobalData->m_timeOfDay );	//set each light to correct values for given time

		for (lindex=0; lindex<TheGlobalData->m_numGlobalLights; lindex++)
		{	m_3DScene->setGlobalLight( m_myLight[lindex], lindex );
		}

	#ifdef SAMPLE_DYNAMIC_LIGHT
		theDynamicLight = NEW_REF(W3DDynamicLight, ());
		Real red = 1;
		Real green = 1;
		Real blue = 0;
		if(red==0 && blue==0 && green==0) {
			red = green = blue = 1;
		}
		theDynamicLight->Set_Ambient( Vector3( red, green, blue ) );
		theDynamicLight->Set_Diffuse( Vector3( red, green, blue) );
		theDynamicLight->Set_Position(Vector3(0, 0, 4));
		theDynamicLight->Set_Far_Attenuation_Range(1, 8);
		// Note: Don't Add_Render_Object dynamic lights.
		m_3DScene->addDynamicLight( theDynamicLight );
	#endif

	}

	// create a new asset manager
	m_assetManager = NEW W3DAssetManager;
	RetailLogicBenchmark::setAssetReportWriter(&writeAssetCacheStats);
	m_assetManager->Register_Prototype_Loader(&_ParticleEmitterLoader );
	m_assetManager->Register_Prototype_Loader(&_AggregateLoader);
	m_assetManager->Set_WW3D_Load_On_Demand( true );

	if (!TheGlobalData->m_headless)
	{
		if (TheGlobalData->m_renderBackend == RENDER_BACKEND_METAL && !Render::Backend_Available(Render::Backend::Metal))
		{
			fprintf(stderr, "ERROR: -renderer metal is not available in this build\n");
			throw ERROR_INVALID_D3D;
		}
		if (TheGlobalData->m_renderBackend == RENDER_BACKEND_VULKAN && !Render::Backend_Available(Render::Backend::Vulkan))
		{
			fprintf(stderr, "ERROR: -renderer vulkan is not available in this build\n");
			throw ERROR_INVALID_D3D;
		}

		if (TheGlobalData->m_incrementalAGPBuf)
		{
			SortingRendererClass::SetMinVertexBufferSize(1);
		}

		// Register SDL3 display size providers for pillarbox before device init
#ifdef SAGE_USE_SDL3
		DX8Wrapper::Set_Display_Size_Provider(SDL3_GetNativeDisplaySize, SDL3_GetWindowSizeInPixels);
#endif

		void *deviceWindow = ApplicationHWnd;
#ifdef SAGE_USE_SDL3
		{
			extern SDL_MetalView TheSDL3MetalView;
			extern SDL_Window* TheSDL3Window;
			const bool metal = TheGlobalData->m_renderBackend == RENDER_BACKEND_METAL;
			std::string layerError;
			m_layerFrame = metal
				? W3DLayerFrame::Create(Render::Backend::Metal, SDL_Metal_GetLayer(TheSDL3MetalView), &layerError)
				: W3DLayerFrame::Create(Render::Backend::Vulkan, TheSDL3Window, &layerError);
			if (!m_layerFrame)
			{
				fprintf(stderr, "ERROR: the %s drawing layer did not start: %s\n", metal ? "Metal" : "Vulkan", layerError.c_str());
				throw ERROR_INVALID_D3D;
			}
			auto interfacePass = std::make_unique<W3DLayerInterface>();
			m_layerInterface = interfacePass.get();
			m_layerFrame->Set_Interface_Pass(std::move(interfacePass));
			if (m_layerFrame->Device().Caps().shaderPipelines)
			{
				W3DShaderLibrary::Open(TheGlobalData->getPath_UserData().str());
				Load_Pipeline_List();
				if (RenderSpikeLog::enabled())
					Render::CreationNoteHook = &RenderSpikeLog::note;
				m_layerWater = std::make_unique<RetailFX::LiveWater>(*m_layerFrame);
			}
			if (TheParticleSystemManager)
				static_cast<W3DParticleSystemManager *>(TheParticleSystemManager)->setMotionLayer(m_layerFrame.get());
		}
#endif
		WW3DErrorType ww3d_result = WW3D::Init( deviceWindow );

		// Decode error type
		const char* error_names[] = {
			"WW3D_ERROR_OK",
			"WW3D_ERROR_GENERIC",
			"WW3D_ERROR_LOAD_FAILED",
			"WW3D_ERROR_SAVE_FAILED",
			"WW3D_ERROR_WINDOW_NOT_OPEN",
			"WW3D_ERROR_INITIALIZATION_FAILED"
		};
		const char* error_name = (ww3d_result >= 0 && ww3d_result <= 5) ? error_names[ww3d_result] : "UNKNOWN";
		fprintf(stderr, "DEBUG: WW3D::Init() returned: %d (%s)\n", ww3d_result, error_name);

		if (ww3d_result != WW3D_ERROR_OK) {
			fprintf(stderr, "ERROR: WW3D::Init() failed with %s - DirectX8/DXVK initialization error\n", error_name);
			throw ERROR_INVALID_D3D;	//failed to initialize.  User probably doesn't have DX 8.1
		}

		// GeneralsX @bugfix felipebraz 16/02/2026 Show window after DirectX8/DXVK initialized
		#ifndef _WIN32
		extern SDL_Window* TheSDL3Window;
		if (TextureAudit::Hidden()) {
			Require_Hidden_Windows("start");
			TextureAudit::Start_Watchdog();
		} else if (TheSDL3Window) {
			fprintf(stderr, "DEBUG: Showing SDL3 window after WW3D init...\n");
			SDL_ShowWindow(TheSDL3Window);
		}
		#endif

		WW3D::Set_Prelit_Mode( WW3D::PRELIT_MODE_LIGHTMAP_MULTI_PASS );
		WW3D::Set_Collision_Box_Display_Mask(0x00);	///<set to 0xff to make collision boxes visible
		WW3D::Enable_Static_Sort_Lists(true);
		WW3D::Set_Thumbnail_Enabled(false);
		WW3D::Set_Screen_UV_Bias( TRUE );  ///< this makes text look good :)

		fprintf(stderr, "[DEBUG-WIN] W3DDisplay::init() - TheGlobalData->m_windowed=%d\n", (int)TheGlobalData->m_windowed);
		setWindowed( TheGlobalData->m_windowed );

		// create a 2D renderer helper
		m_2DRender = NEW Render2DClass;
		DEBUG_ASSERTCRASH( m_2DRender, ("Cannot create Render2DClass") );

		WW3DErrorType renderDeviceError;
		Int attempt = 0;
		do
		{
			switch (attempt)
			{
			case 0:
			{
				UnsignedInt initXRes = TheGlobalData->m_xResolution;
				UnsignedInt initYRes = TheGlobalData->m_yResolution;
				#ifdef SAGE_USE_SDL3
				if (!getWindowed())
				{
					SDL3_ClampFullscreenGameResolution(initXRes, initYRes);
					TheWritableGlobalData->m_xResolution = initXRes;
					TheWritableGlobalData->m_yResolution = initYRes;
				}
				#endif
				setWidth( initXRes );
				setHeight( initYRes );
				setBitDepth( DEFAULT_DISPLAY_BIT_DEPTH );
				break;
			}
			case 1:
			{
				// Getting the device at the default bit depth (32) didn't work, so try
				// getting a 16 bit display.  (Voodoo 1-3 only supported 16 bit.) jba.
				setBitDepth( MIN_DISPLAY_BIT_DEPTH );
				break;
			}
			case 2:
			{
				// TheSuperHackers @bugfix xezon 11/06/2025 Now tries a safe default resolution
				// if the custom resolution did not succeed. This is unlikely to happen but is possible
				// if the user writes an unsupported resolution in the Option Preferences or if the
				// graphics adapter does not support the minimum display resolution to begin with.
				Int xres = DEFAULT_DISPLAY_WIDTH;
				Int yres = DEFAULT_DISPLAY_HEIGHT;
				Int bitDepth = DEFAULT_DISPLAY_BIT_DEPTH;
				Int displayModeCount = getDisplayModeCount();
				Int displayModeIndex = 0;
				for (; displayModeIndex < displayModeCount; ++displayModeIndex)
				{
					getDisplayModeDescription(displayModeIndex, &xres, &yres, &bitDepth);
					if (xres * yres >= DEFAULT_DISPLAY_WIDTH * DEFAULT_DISPLAY_HEIGHT)
						break; // Is good enough. Use it.
				}
				TheWritableGlobalData->m_xResolution = xres;
				TheWritableGlobalData->m_yResolution = yres;
				setWidth( xres );
				setHeight( yres );
				setBitDepth( bitDepth );
				break;
			}
			}

			// TheSuperHackers @feature Mauller 13/03/2026 Add native MSAA support, must be set before creating render device
			if (const char *testMsaa = std::getenv("GENERALSX_TEST_MSAA"))
			{
				TheWritableGlobalData->m_antiAliasLevel = static_cast<UnsignedInt>(std::strtoul(testMsaa, nullptr, 10));
				fprintf(stderr, "TEST msaa requested=%u\n", TheWritableGlobalData->m_antiAliasLevel);
			}
			WW3D::Set_MSAA_Mode((WW3D::MultiSampleModeEnum)TheWritableGlobalData->m_antiAliasLevel);

			renderDeviceError = WW3D::Set_Render_Device(
				0,
				getWidth(),
				getHeight(),
				getBitDepth(),
				getWindowed(),
				true );

			// TheSuperHackers @info Update the MSAA mode that was set as some GPU's may not support certain levels
			// Texture filtering must also be updated after render device initialization
			if (renderDeviceError == WW3D_ERROR_OK) {
				TheWritableGlobalData->m_antiAliasLevel = (UnsignedInt)WW3D::Get_MSAA_Mode();
				WW3D::Set_Texture_Filter(TheWritableGlobalData->m_textureFilteringMode);
				TheWritableGlobalData->m_textureFilteringMode = WW3D::Get_Texture_Filter();
				WW3D::Set_Anisotropy_Level(TheWritableGlobalData->m_textureAnisotropyLevel);
				TheWritableGlobalData->m_textureAnisotropyLevel = WW3D::Get_Anisotropy_Level();
			}

			++attempt;
		}
		while (attempt < 3 && renderDeviceError != WW3D_ERROR_OK);

		if (renderDeviceError != WW3D_ERROR_OK)
		{
			fprintf(stderr, "ERROR: WW3D could not create a Direct3D render device (%d)\n", renderDeviceError);
			fflush(stderr);
			WW3D::Shutdown();
			WWMath::Shutdown();
			throw ERROR_INVALID_D3D;	//failed to initialize.  User probably doesn't have DX 8.1
			DEBUG_CRASH( ("Unable to set render device") );
			return;
		}
		// GeneralsX @bugfix Jaredl-Dev 28/08/2026 Import display-based texture depth and normalize it for WW3D.
		// Upstream PR: https://github.com/TheSuperHackers/GeneralsGameCode/pull/3181
		WW3D::Set_Texture_Bitdepth(getBitDepth() == 16 ? 16 : 32);

		#ifdef SAGE_USE_SDL3
		SDL3_ApplyWindowModeForRenderConfig(getWindowed(), getWidth(), getHeight());
		#endif

		//Check if level was never set and default to setting most suitable for system.
		retailAutomaticLOD = STATIC_GAME_LOD_UNKNOWN;
		if (TheGameLODManager->getStaticLODLevel() == STATIC_GAME_LOD_UNKNOWN)
		{
			{
				OptionPreferences preferences;
				retailAutomaticVolumeShadows = preferences.get3DShadowsEnabled();
				retailAutomaticLOD = TheGameLODManager->getRecommendedStaticLODLevel();
			}
			TheGameLODManager->setStaticLODLevel(TheGameLODManager->getRecommendedStaticLODLevel());
		}
		else
		{
			//Static LOD level was applied during GameLOD manager init except for texture reduction
			//which needs to be applied here.
			TheGameClient->setTextureLOD(TheWritableGlobalData->m_textureReductionFactor);
		}

		if (TheGlobalData->m_displayGamma != 1.0f)
			setGamma(TheGlobalData->m_displayGamma,0.0f,1.0f,FALSE);
	}

	if (!TheGlobalData->m_headless && !DX8Wrapper::Has_Stencil())
		TheWritableGlobalData->m_enableBehindBuildingMarkers = FALSE;

	initAssets();

	if (!TheGlobalData->m_headless)
	{
		init2DScene();
		init3DScene();
		W3DShaderManager::init();

		TheW3DPostProcess = NEW W3DPostProcess;
		TheW3DPostProcess->init();

		// Create and initialize the debug display
		m_nativeDebugDisplay = NEW W3DDebugDisplay();
		m_debugDisplay = m_nativeDebugDisplay;
		if ( m_nativeDebugDisplay )
		{
			m_nativeDebugDisplay->init();
			GameFont *font;

			if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
			{
				font=TheFontLibrary->getFont(
					TheGlobalLanguageData->m_nativeDebugDisplay.name,
					TheGlobalLanguageData->m_nativeDebugDisplay.size,
					TheGlobalLanguageData->m_nativeDebugDisplay.bold);
			}
			else
				font=TheFontLibrary->getFont( "FixedSys", 8, FALSE );

			m_nativeDebugDisplay->setFont( font );
			m_nativeDebugDisplay->setFontHeight( 13 );
			m_nativeDebugDisplay->setFontWidth( 9 );
		}

		DX8WebBrowser::Initialize();
	}

	if (TheGlobalData->m_renderThread && !TheGlobalData->m_headless)
	{
		m_renderThread = std::make_unique<W3DRenderThread>([this] { drawFrame(); });
		m_renderThread->start();
		std::fprintf(stderr, "RENDER_THREAD on\n");
	}
	else
	{
		std::fprintf(stderr, "RENDER_THREAD off\n");
	}
	std::fflush(stderr);

	m_initialized = true;
	if( TheGlobalData->m_displayDebug )
	{
		m_debugDisplayCallback = StatDebugDisplay;
	}
}

// W3DDisplay::reset ===========================================================
/** Reset the W3D display system.  Here we need to
  * remove the objects from the previous map. */
//=============================================================================
void W3DDisplay::clearPrepared2D()
{
	m_interface2DCommands.Clear();
	for (auto &source : m_preparedVideoSources)
		REF_PTR_RELEASE(source.texture);
	m_preparedVideoSources.clear();
	for (View *view = m_viewList; view; view = getNextView(view))
		view->clearOverlay2D();
	m_hasPrepared2D = FALSE;
}

void W3DDisplay::reset()
{
	if( m_assetManager )
		m_assetManager->Clear_Missing_Render_Objects();
	clearPrepared2D();
	for (View *view = m_viewList; view; view = getNextView(view))
		view->clearRenderCamera();
	if (m_layerFrame)
	{
		m_layerFrame->Buffers().Reset_Map_Meshes();
		if (auto *terrain = m_layerFrame->Terrain())
			terrain->Reset_Map();
	}

	W3DBuffDraw::reset();

	Display::reset();
	SnowManager::resetDrawSnapshot();
	m_preparedShadowCameraPos = {0.0f, 0.0f, 0.0f};
	m_hasPreparedShadowCameraPos = FALSE;
	if (m_cinematicDisplayString)
		m_cinematicDisplayString->setText(UnicodeString::TheEmptyString);

	if (TheW3DPostProcess)
	{
		TheW3DPostProcess->reset();
	}

	// TheSuperHackers @tweak Discard the current glyphs and start with a clean slate.
	// This can reduce the memory overhead from glyphs that are no longer needed from here on.
	WW3DAssetManager::Get_Instance()->Free_All_FontChars_Glyph_Caches();

	// Remove all render objects.

	if (m_3DScene != nullptr)
	{
		SceneIterator *sceneIter = m_3DScene->Create_Iterator();
		sceneIter->First();
		while(!sceneIter->Is_Done()) {
			RenderObjClass * robj = sceneIter->Current_Item();
			robj->Add_Ref();
			m_3DScene->Remove_Render_Object(robj);
			robj->Release_Ref();
			sceneIter->Next();
		}
		m_3DScene->Destroy_Iterator(sceneIter);
	}

	m_isClippedEnabled = FALSE;

	// release any unused assets from W3D
	/// @todo really need that "scene abstraction", having this stuff in the display is icky
	m_assetManager->Release_Unused_Assets();
	DX8Wrapper::Flush_Deferred_Resource_Releases();

	if (TheWritableGlobalData)
		TheWritableGlobalData->m_drawSkyBox =0;
}

#define START_CUMU_FRAME (std::max(1u, static_cast<UnsignedInt>(LOGICFRAMES_PER_SECOND / 2)))

void W3DDisplay::updateAverageFPS()
{
	if (FixedClock::isRunning())
	{
		m_currentFPS = std::round(TheFramePacer->getUpdateFps());
		m_averageFPS = m_currentFPS;
		return;
	}

	constexpr const Int FPS_HISTORY_SIZE = 30;

	static Int64 lastUpdateTime64 = 0;
	static Int historyOffset = 0;
	static Real fpsHistory[FPS_HISTORY_SIZE] = {0};

	const Int64 freq64 = getPerformanceCounterFrequency();
	const Int64 time64 = getPerformanceCounter();

#if defined(RTS_DEBUG)
	if (TheGameLogic->getFrame() == START_CUMU_FRAME)
	{
		m_timerAtCumuFPSStart = time64;
	}
#endif

	const Int64 timeDiff = time64 - lastUpdateTime64;

	// convert elapsed time to seconds
	Real elapsedSeconds = (Real)timeDiff/(Real)freq64;

	// append new sample to fps history.
	if (historyOffset >= FPS_HISTORY_SIZE)
		historyOffset = 0;

	m_currentFPS = 1.0f/elapsedSeconds;
	fpsHistory[historyOffset++] = m_currentFPS;

	// determine average frame rate over our past history.
	const Real sum = std::accumulate(fpsHistory, fpsHistory + FPS_HISTORY_SIZE, 0.0f);
	m_averageFPS = sum / FPS_HISTORY_SIZE;

	lastUpdateTime64 = time64;
}

#if defined(RTS_DEBUG)	//debug hack to view object under mouse stats
ICoord2D TheMousePos;
#endif

// W3DDisplay::gatherDebugStats ===================================================
/** Compute and display debug stats on screen */
//=============================================================================
void W3DDisplay::gatherDebugStats()
{
	static UnsignedInt s_framesRenderedSinceLastUpdate = 0;
	static Int64 s_lastUpdateTime64 = 0;
	static double s_timeSinceLastUpdateInSecs = 0.0;
	static Int s_drawCallsSinceLastUpdate = 0;
	static Int s_sortedPolysSinceLastUpdate = 0;

	// allocate the display strings if needed
	if( m_displayStrings[0] == nullptr )
	{
		GameFont *font;
		if (TheGlobalLanguageData && TheGlobalLanguageData->m_nativeDebugDisplay.name.isNotEmpty())
		{
			font=TheFontLibrary->getFont(
				TheGlobalLanguageData->m_nativeDebugDisplay.name,
				TheGlobalLanguageData->m_nativeDebugDisplay.size,
				TheGlobalLanguageData->m_nativeDebugDisplay.bold);
		}
		else
			font = TheFontLibrary->getFont( "FixedSys", 8, FALSE );

		for (int i = 0; i < DisplayStringCount; i++)
		{
			if (m_displayStrings[i] == nullptr)
			{
				m_displayStrings[i] = TheDisplayStringManager->newDisplayString();
				DEBUG_ASSERTCRASH( m_displayStrings[i], ("Failed to create DisplayString") );
				m_displayStrings[i]->setFont( font );
			}
		}

	}

	if (m_benchmarkDisplayString == nullptr)
	{
		GameFont *thisFont = TheFontLibrary->getFont( "FixedSys", 8, FALSE );
		m_benchmarkDisplayString = TheDisplayStringManager->newDisplayString();
		DEBUG_ASSERTCRASH( m_benchmarkDisplayString, ("Failed to create DisplayString") );
		m_benchmarkDisplayString->setFont( thisFont );
	}

	++s_framesRenderedSinceLastUpdate;
  s_drawCallsSinceLastUpdate += Debug_Statistics::Get_Draw_Calls();
	s_sortedPolysSinceLastUpdate += Debug_Statistics::Get_Sorting_Polygons();

	Int64 freq64 = getPerformanceCounterFrequency();
	Int64 time64 = getPerformanceCounter();

	s_timeSinceLastUpdateInSecs = ((double)(time64 - s_lastUpdateTime64) / (double)(freq64));

#ifdef EXTENDED_STATS
		static FILE *pListFile = nullptr;
		static Int64 lastFrameTime=0;
		static samples = 0;
		if (pListFile == nullptr) {
			pListFile = fopen("FrameRateLog.txt", "w");
		}
		samples++;
		if (pListFile && lastFrameTime && samples<100) {
			float timeSinceLastFrame = (float)((double)(time64-lastFrameTime) / (double)(freq64));
			fprintf(pListFile, "%d ", (int)(1/timeSinceLastFrame));
		}
		lastFrameTime = time64;
#endif

	// we update stats on a delay
	const Real UPDATE_RATE_SECS = 2.0;
	if( s_timeSinceLastUpdateInSecs >= UPDATE_RATE_SECS || TheGlobalData->m_constantDebugUpdate )
	{
		UnicodeString unibuffer, unibuffer2;
		UnicodeString fpsString;

		// setup texture stats
		Debug_Statistics::Record_Texture_Mode(Debug_Statistics::RECORD_TEXTURE_SIMPLE/*RECORD_TEXTURE_NONE*/);

		// frames per second
		double fps = (Real)s_framesRenderedSinceLastUpdate / s_timeSinceLastUpdateInSecs;
		double drawsPerFrame = Debug_Statistics::Get_Draw_Calls(); //(Real)s_drawCallsSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double sortPolysPerFrame = Debug_Statistics::Get_Sorting_Polygons();  //(Real)s_sortedPolysSinceLastUpdate / (Real)s_framesRenderedSinceLastUpdate;
		double skinDrawsPerFrame = Debug_Statistics::Get_DX8_Skin_Renders();

		if (fps<0.1) fps = 0.1;

		double ms = 1000.0f/fps;


#if defined(RTS_DEBUG)
		double cumuTime = ((double)(time64 - m_timerAtCumuFPSStart) / (double)(freq64));
		if (cumuTime < 0.0) cumuTime = 0.0;
		Int numFrames = (Int)TheGameLogic->getFrame() - (Int)START_CUMU_FRAME;
		double cumuFPS = (numFrames > 0 && cumuTime > 0.0) ? (numFrames / cumuTime) : 0.0;
		double skinPolysPerFrame = Debug_Statistics::Get_DX8_Skin_Polygons();

		Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d [cumu FPS=%.2f] draws: %.2f sort: %.2f", fps, ms, LOD, cumuFPS, drawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit)
				unibuffer.format( L"%.2f/%d FPS, ", fps, TheFramePacer->getFramesPerSecondLimit());
		else
				unibuffer.format( L"%.2f FPS, ", fps);

		unibuffer2.format( L"%.2fms [cumuFPS=%.2f] draws: %d skins: %d sortP: %d skinP: %d LOD %d", ms, cumuFPS, (Int)drawsPerFrame,(Int)skinDrawsPerFrame,(Int)sortPolysPerFrame, (Int)skinPolysPerFrame, LOD);
		unibuffer.concat(unibuffer2);
#else
		//Int LOD = TheGlobalData->m_terrainLOD;
		//unibuffer.format( L"FPS: %.2f, %.2fms mapLOD=%d draws: %.2f sort %.2f", fps, ms, LOD, drawsPerFrame,sortPolysPerFrame);
		unibuffer.format( L"FPS: %.2f, %.2fms draws: %.2f skins: %.2f sort %.2f", fps, ms, drawsPerFrame,skinDrawsPerFrame,sortPolysPerFrame);
		if (TheGlobalData->m_useFpsLimit)
		{
			unibuffer2.format(L", FPSLock %d",TheGlobalData->m_framesPerSecondLimit);
			unibuffer.concat(unibuffer2);
		}
#endif

		if (TheNetwork != nullptr) {
			fpsString.format( L"FPS: %.2f (Buf: %d)", fps, TheNetwork->getBufferedFramesAvailable() );
		} else {
			fpsString.format( L"FPS: %.2f", fps);
		}
		m_benchmarkDisplayString->setText( fpsString );

		Int polyPerFrame = Debug_Statistics::Get_DX8_Polygons();

#ifdef EXTENDED_STATS
		static float gameOverheadMS = 0.0f;
		static float consoleMS = 0.0f;
		static float threeDOverheadMS = 0.0f;
		static float terrainMS = 0.0f;
		static float objectMS = 0.0f;
		static float overlapMS = 0.0f;
		static int  extendedStats = 0;
		const int SHOW_STATS_TIME=12; // show extended stats for 5 cycles == 10 seconds.
		static enum {disabled, sync, gameOverhead, console, threeDOverhead, terrain, objects, overlap, normal} statMode = disabled;

		if (statMode == sync) {
			extendedStats = SHOW_STATS_TIME;
			statMode = gameOverhead;
		} else if (statMode == gameOverhead) {
			gameOverheadMS = ms;
			statMode = console;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == console) {
			consoleMS = ms;
			statMode = threeDOverhead;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == threeDOverhead) {
			threeDOverheadMS = ms;
			statMode = terrain;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == terrain) {
			terrainMS = ms;
			statMode = objects;
			DX8Wrapper::stats.m_disableOverhead = true;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == objects) {
			objectMS = ms;
			statMode = overlap;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = (int)(terrainMS);
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == overlap) {
			overlapMS = ms;
			statMode = normal;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = false;
			DX8Wrapper::stats.m_disableWater = false;
			DX8Wrapper::stats.m_disableObjects = false;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_sleepTime = 0;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
		} else if (statMode == normal) {
			overlapMS = (ms + ((int)terrainMS) - overlapMS );
			statMode = disabled;
			extendedStats = SHOW_STATS_TIME;

			// Done collecting stats. Re-enable stuff
			DX8Wrapper::stats.m_disableConsole = false;
			DX8Wrapper::stats.m_debugLinesToShow = -1;
		} else if (!DX8Wrapper::stats.m_showingStats) {
			// start collecting extended info.
			DX8Wrapper::stats.m_showingStats = true;
			DX8Wrapper::stats.m_disableOverhead = false;
			DX8Wrapper::stats.m_disableTerrain = true;
			DX8Wrapper::stats.m_disableWater = true;
			DX8Wrapper::stats.m_disableObjects = true;
			DX8Wrapper::stats.m_disableConsole = true;
			DX8Wrapper::stats.m_debugLinesToShow = 1;
			statMode = sync;
			gameOverheadMS = 0.0f;
			threeDOverheadMS = 0.0f;
			terrainMS = 0.0f;
			objectMS = 0.0f;
		}
		if (statMode != disabled) {
			unibuffer.format(L"FPS: %.2f, %.2fms - Collecting extended stats.", fps, ms);
		} else if (extendedStats>0) {
			extendedStats--;
			unibuffer.format( L"FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms",
				fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
			if (extendedStats==SHOW_STATS_TIME-2) {
				char bufferA[ 256 ];
				snprintf(bufferA, ARRAY_SIZE(bufferA), "FPS: %.2f, %.2fms - OH %.2fms, Console %.2fms, 3D OH %.2fms, Terrain %.2fms, Obs %.2fms, CPU %.2fms\n", fps, ms, gameOverheadMS, consoleMS, threeDOverheadMS, terrainMS, objectMS, overlapMS);
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "\n%s", bufferA);
				}
				snprintf(bufferA, ARRAY_SIZE(bufferA), "Polygons: per frame %d, per second %d\n", polyPerFrame, (Int)(polyPerFrame*fps));
				::OutputDebugString(bufferA);
				if (pListFile) {
					fprintf(pListFile, "%s", bufferA);
					fflush(pListFile);
				}
			}
		}
 		if (pListFile) {
			fprintf(pListFile, "\nFPS: %.2f, %.2fms\n", fps, ms);
			fflush(pListFile);
		}
		if (pListFile) {
			samples = 0;
			if (statMode != disabled) {
				fprintf(pListFile, "Stat%d-", statMode);
			}
		}

#endif
		// check for debug D3D
		Bool debugD3D=false;
		RegistryClass registry ("Software\\Microsoft\\Direct3d");
		if (registry.Is_Valid ()) {
			if (registry.Get_Int ("LoadDebugRuntime", 0) == 1) {
				debugD3D = true;
			}
		}
		if (debugD3D) {
			unibuffer.concat(L", DEBUG D3D");
		}
#ifdef RTS_DEBUG
		unibuffer.concat(L", DEBUG app");
#endif

		m_displayStrings[FPS]->setText( unibuffer );

		// Actual GameLogic frame number
		unibuffer.format(L"Frame: %d", TheGameLogic->getFrame());
		m_displayStrings[Frame]->setText( unibuffer );

		// polygons this frame
		unibuffer.format( L"Polygons: per frame %d, per second %d", polyPerFrame,
				(Int)(polyPerFrame*fps));
		m_displayStrings[Polygons]->setText( unibuffer );

		// vertices this frame
		unibuffer.format( L"Vertices: %d", Debug_Statistics::Get_DX8_Vertices() );
		m_displayStrings[Vertices]->setText( unibuffer );

		//
		// I'm adjusting the texture memory usage counter by subtracting
		// out the terrain alpha texture (since it's really == terrain texture).
		//
		unibuffer.format( L"Video RAM: %d", Debug_Statistics::Get_Record_Texture_Size() - 1376256 );
		m_displayStrings[VideoRam]->setText( unibuffer );

		s_lastUpdateTime64 = time64;
		s_timeSinceLastUpdateInSecs = 0.0f;
		s_framesRenderedSinceLastUpdate = 0;
		s_drawCallsSinceLastUpdate = 0;
		s_sortedPolysSinceLastUpdate = 0;

		// terrain stats
		unibuffer.format( L"3-Way Blends: %d/%d, Shoreline Blends: %d/%d", TheTerrainRenderObject->getNumExtraBlendTiles(TRUE),
			TheTerrainRenderObject->getNumExtraBlendTiles(FALSE),
			TheTerrainRenderObject->getNumShoreLineTiles(TRUE),
			TheTerrainRenderObject->getNumShoreLineTiles(FALSE));
		m_displayStrings[TerrainStats]->setText( unibuffer );

		// misc debug info
		Coord3D camPos = TheTacticalView->getPosition();
		Real zoom = TheTacticalView->getZoom();
		Real pitch = TheTacticalView->getPitch();
		Real FXPitch = TheTacticalView->getFXPitch();
		Real angle = TheTacticalView->getAngle();
		Real FOV = TheTacticalView->getFieldOfView();
		Real terrainHeight = TheTacticalView->getTerrainHeightAtPivot();
		Real actualHeightAboveGround = TheTacticalView->getCurrentHeightAboveGround();

		unibuffer.format(
			L"Camera zoom: %.3f, pitch: %.2f, FXpitch: %.2f, yaw: %.2f, pos: (%.2f, %.2f, %.2f), FOV: %.2f\n"
			L"Height above ground: %.2f, Terrain height at camera pivot: %.2f",
			zoom,
			RAD_TO_DEGF(pitch),
			RAD_TO_DEGF(FXPitch),
			RAD_TO_DEGF(angle),
			camPos.x, camPos.y, camPos.z,
			RAD_TO_DEGF(FOV),
			actualHeightAboveGround, terrainHeight );

		m_displayStrings[DebugInfo]->setText( unibuffer );

		// display the keyboard modifier and mouse states.
		unibuffer.format( L"States: " );
		if( TheKeyboard->isShift() )
		{
			unibuffer.concat( L"Shift(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LSHIFT )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RSHIFT )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}
		if( TheKeyboard->isCtrl() )
		{
			unibuffer.concat( L"Ctrl(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LCONTROL )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RCONTROL )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}
		if( TheKeyboard->isAlt() )
		{
			unibuffer.concat( L"Alt(" );
			if( TheKeyboard->getModifierFlags() & KEY_STATE_LALT )
			{
				unibuffer.concat( L"L" );
			}
			if( TheKeyboard->getModifierFlags() & KEY_STATE_RALT )
			{
				unibuffer.concat( L"R" );
			}
			unibuffer.concat( L") " );
		}

		const MouseIO *mouseStatus = TheMouse->getMouseStatus();

		if( mouseStatus->leftState )
		{
			unibuffer.concat( L"LMB " );
		}
		if( mouseStatus->middleState )
		{
			unibuffer.concat( L"MMB " );
		}
		if( mouseStatus->rightState )
		{
			unibuffer.concat( L"RMB " );
		}

		Object *object = nullptr;
#if defined(RTS_DEBUG)	//debug hack to view object under mouse stats
		Drawable *draw = 	TheTacticalView->pickDrawable(&TheMousePos, FALSE, (PickType)0xffffffff );
#else
		Drawable *draw = TheGameClient->findDrawableByID( TheInGameUI->getMousedOverDrawableID() );
#endif
		if( draw  )
			object = draw->getObject();
		if( object )
		{
			unibuffer2.format( L"Moused over object: %S (%d) ", object->getTemplate()->getName().str(), object->getID() );
			unibuffer.concat( unibuffer2 );
		}
		else
		{
			unibuffer.concat( L"Moused over object: TERRAIN " );
		}

		m_displayStrings[ KEY_MOUSE_STATES ]->setText( unibuffer );

		//display the x and y mouse coordinates
		const MouseIO *mouseIO = TheMouse->getMouseStatus();
		Coord3D worldPos;
		if( TheTacticalView->screenToTerrain(&mouseIO->pos, &worldPos) )
		{
			unibuffer.format( L"Mouse position: screen: (%d, %d), world: (%g, %g, %g)",
				mouseIO->pos.x, mouseIO->pos.y, worldPos.x, worldPos.y, worldPos.z);
		}
		else
		{
			unibuffer.format( L"Mouse position: screen: (%d, %d), world: none",
				mouseIO->pos.x, mouseIO->pos.y);
		}
		m_displayStrings[MousePosition]->setText( unibuffer );

		//display the number of particles in the world and being displayed on screen
		Int totalParticles = TheParticleSystemManager->getParticleCount();
		Int onScreenParticleCount = TheParticleSystemManager->getOnScreenParticleCount();
		unibuffer.format( L"Particles: %d in world, %d being displayed", totalParticles, onScreenParticleCount );
		m_displayStrings[Particles]->setText( unibuffer );

		//display the terrain-conforming particle load
		unibuffer.format( L"Terrain Particles: %d tris, %d draws",
			Debug_Statistics::Get_Terrain_Particle_Triangles(),
			Debug_Statistics::Get_Terrain_Particle_Batches() );
		m_displayStrings[TerrainParticles]->setText( unibuffer );

		//display the number of objects in the world
		UnsignedInt objCount = TheGameLogic->getObjectCount();
		UnsignedInt objScreenCount = TheGameClient->getRenderedObjectCount();

		unibuffer.format(L"Objects: %d in world, %d being displayed", objCount, objScreenCount );
		m_displayStrings[Objects]->setText( unibuffer );

		// Network incoming bandwidth stats
		if (TheNetwork != nullptr) {
			unibuffer.format(L"IN: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getIncomingBytesPerSecond(), TheNetwork->getIncomingPacketsPerSecond());
			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
			unibuffer.format(L"OUT: %.2f bytes/sec, %.2f packets/sec",
				TheNetwork->getOutgoingBytesPerSecond(), TheNetwork->getOutgoingPacketsPerSecond());
			m_displayStrings[NetOutgoing]->setText( unibuffer );

			// Network performance stats
			unibuffer.format(L"Run Ahead: %d, Net FPS: %d, Packet arrival cushion: %d",
				TheNetwork->getRunAhead(), TheNetwork->getFrameRate(), TheNetwork->getPacketArrivalCushion());
			m_displayStrings[NetStats]->setText( unibuffer );

			// Client frame rate averages for all players in the game.  This only works right for the packet router.
			unibuffer.clear();
			Int numPlayers = TheNetwork->getNumPlayers();
			for (Int i = 0; i < numPlayers; ++i) {
				UnicodeString tempstr;
				tempstr.format(L"%s: %d ", TheNetwork->getPlayerName(i).str(), TheNetwork->getSlotAverageFPS(i));
				unibuffer.concat(tempstr);
			}
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		} else {
//			unibuffer.format(L"IN: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetIncoming]->setText( unibuffer );

			// Network outgoing bandwidth stats
//			unibuffer.format(L"OUT: 0.0 bytes/sec, 0.0 packets/sec");
//			m_displayStrings[NetOutgoing]->setText( unibuffer );
			unibuffer.clear();
//			unibuffer.format(L"Network not present");
			m_displayStrings[NetOutgoing]->setText(unibuffer);
			m_displayStrings[NetIncoming]->setText(unibuffer);
			m_displayStrings[NetStats]->setText(unibuffer);
			m_displayStrings[NetFPSAverages]->setText( unibuffer );
		}

		// selected object info stats
		unibuffer.format( L"Select Info: '%d' drawables selected", TheInGameUI->getSelectCount() );



		//Sorry, guys. I need a special kluge here to get constantdebug results for angry mob.
		//Do no be cross with me.
		//if there is not exactly one drawable selected it will report on the moused-over drawable
		if (TheInGameUI->getSelectCount() == 1)
			draw = TheInGameUI->getFirstSelectedDrawable();


		if( draw )
		{
			Object *obj = draw->getObject();
			AsciiString objectName;

			objectName.set( "No-Name" );
			if( obj && obj->getName().isEmpty() == FALSE )
				objectName = obj->getName();

			unibuffer.format( L"Select Info: '%S'(%S) at (%.3f,%.3f,%.3f)",
												draw->getTemplate()->getName().str(),
												objectName.str(),
												draw->getPosition()->x,
												draw->getPosition()->y,
												draw->getPosition()->z
											);

			const PhysicsBehavior *physics = obj->getPhysics();
			PhysicsTurningType turnType = physics ? physics->getTurning() : TURN_NONE;

			const DrawableLocoInfo *locoInfo = draw->getLocoInfo();
			if( locoInfo )
			{
				unibuffer2.format( L"\nPhysics Info -- Turn: %d, Pitch(accel): %.3f(%.3f), Roll(accel): %.3f(%.3f)",
													 turnType,
													 locoInfo->m_accelerationPitch, locoInfo->m_accelerationPitchRate,
													 locoInfo->m_accelerationRoll, locoInfo->m_accelerationRollRate );
				unibuffer.concat( unibuffer2 );
			}






			// (gth) compute some stats about the rendering cost of this drawable
#if defined(RTS_DEBUG)
			RenderCost rcost;
			for (DrawModule** dm = draw->getDrawModules(); *dm; ++dm)
			{
				(*dm)->getRenderCost(rcost);
			}
			if (rcost.getDrawCallCount() > 0)
			{
				unibuffer2.format( L"\ndraw calls: %d(+%d) sort meshes: %d skins: %d  bones: %d",rcost.getDrawCallCount(),rcost.getShadowDrawCount(),rcost.getSortedMeshCount(),rcost.getSkinMeshCount(),rcost.getBoneCount());
				unibuffer.concat( unibuffer2 );
			}
#endif

			unibuffer.concat( L"\nModelStates: " );
			ModelConditionFlags mcFlags = draw->getModelConditionFlags();
			const int numEntriesPerLine = 4;
			int lineCount = 0;

			for( int i = 0; i < MODELCONDITION_COUNT; i++ )
			{
				if( mcFlags.test( i ) )
				{
					unibuffer2.format( L"%S ", ModelConditionFlags::getBitNames()[ i ] );
					unibuffer.concat( unibuffer2 );
					lineCount++;
					if( lineCount == numEntriesPerLine )
					{
						lineCount = 0;
						unibuffer.concat( L"\n" );
					}
				}
			}

			//Render ALL modelcondition statii

		}
		m_displayStrings[ SelectedInfo ]->setText( unibuffer );

	}

}

// W3DDisplay::drawDebugStats =================================================
/** Draw debug statistics */
//=============================================================================
void W3DDisplay::drawDebugStats()
{
	Int	x = 3;
	Int	y = 30;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = DisplayStringCount;
#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_debugLinesToShow > -1)
	{
		linesOfStrings = DX8Wrapper::stats.m_debugLinesToShow;
	}

#endif


	Int w, h;
	for (int i = 0; i < linesOfStrings; i++)
	{
		m_displayStrings[i]->draw( x, y, textColor, dropColor );
		m_displayStrings[i]->getSize(&w, &h);
		y += h;
	}

}

// W3DDisplay::drawFPSStats =================================================
/** Draw the FPS on the screen */
//=============================================================================
void W3DDisplay::drawFPSStats()
{
	Int	x = 3;
	Int	y = 20;
	Color textColor = GameMakeColor( 255, 255, 255, 255 );
	Color dropColor = GameMakeColor( 0, 0, 0, 255 );

	int linesOfStrings = 1;

	for (int i = 0; i < linesOfStrings; i++)
	{
		m_benchmarkDisplayString->draw( x, y, textColor, dropColor );
	}
}


//=============================================================================
void StatDebugDisplay( DebugDisplayInterface *, void *, FILE *fp )
{
	DEBUG_CRASH(("This should never be called directly, but is just a placeholder for drawDebugStats()"));
}

// W3DDisplay::drawCurrentDebugDisplay =================================================
/** Draw current debug display */
//=============================================================================
void W3DDisplay::drawCurrentDebugDisplay()
{
	if (m_debugDisplayCallback == StatDebugDisplay)
	{
		drawDebugStats();
	}
	else
	{
		if ( m_debugDisplay && m_debugDisplayCallback )
		{
			m_debugDisplay->reset();
			m_debugDisplayCallback( m_debugDisplay, m_debugDisplayUserData, nullptr );
		}
	}
}

// W3DDisplay::calculateTerrainLOD =================================================
/** Calculates an adequately speedy terrain Level Of Detail. */
//=============================================================================
void W3DDisplay::calculateTerrainLOD()
{
	const Int NUM_SAMPLES=20;
	const Int NUM_TO_DISCARD=5;

	Int64 freq64 = getPerformanceCounterFrequency();

	char buf[_MAX_PATH];
	float frameTime = 0;
	float maxTimeLimit = TheGlobalData->m_terrainLODTargetTimeMS/1000.0f;
	TerrainLOD goodLOD = TERRAIN_LOD_MIN;
	TerrainLOD curLOD = TERRAIN_LOD_AUTOMATIC;
	Int count = 0;
#ifdef RTS_DEBUG
	// just go to TERRAIN_LOD_NO_WATER, mirror off.
	TheWritableGlobalData->m_terrainLOD = TERRAIN_LOD_NO_WATER;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
	return;
#endif
	do {
		Int i;
		float timeForFrame=0;
		frameTime = 0;
		switch(curLOD) {
			default: curLOD = TERRAIN_LOD_DISABLE; break;
			case TERRAIN_LOD_AUTOMATIC: curLOD = TERRAIN_LOD_MAX; break;
			case TERRAIN_LOD_MAX: curLOD = TERRAIN_LOD_NO_WATER; break;
			case TERRAIN_LOD_NO_WATER: curLOD = TERRAIN_LOD_DISABLE; break;
		}
		if (curLOD == TERRAIN_LOD_DISABLE) {
			break;
		}
		TheWritableGlobalData->m_terrainLOD = curLOD;
		m_3DScene->drawTerrainOnly(true);
		TheTerrainRenderObject->adjustTerrainLOD(0);
		for (i=0; i<NUM_SAMPLES; i++) {
			Int64 startTime64 = getPerformanceCounter();
			// start render block
			updateViews();
			if (WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ) ) == WW3D_ERROR_OK)
			{
				// draw all views of the world
				drawViews();
				// render is all done!
				WW3D::End_Render();
			}
			Int64 time64 = getPerformanceCounter();
			timeForFrame = (float)((double)(time64-startTime64) / (double)(freq64));
			snprintf(buf, ARRAY_SIZE(buf), "%.2fms ", timeForFrame*1000.0f);
			::OutputDebugString(buf);
			if (i>=NUM_TO_DISCARD) {
				frameTime += timeForFrame;
				if (i>NUM_TO_DISCARD+1 &&
					(timeForFrame / ((i+1)-NUM_TO_DISCARD)) > 2*maxTimeLimit) {
					i++;
					break;
				}
			}
		}
		frameTime /= ((i)-NUM_TO_DISCARD);
		count++;
		snprintf(buf, ARRAY_SIZE(buf), "\n LOD %d, time %.2fms\n", curLOD, frameTime*1000.0f);
		::OutputDebugString(buf);
		if (frameTime<maxTimeLimit && goodLOD<curLOD) {
			goodLOD = curLOD;
		}
		if (frameTime < maxTimeLimit) break;
	} while (count<10);

	TheWritableGlobalData->m_terrainLOD = goodLOD;
	m_3DScene->drawTerrainOnly(false);
	TheTerrainRenderObject->adjustTerrainLOD(0);
#ifdef RTS_DEBUG
	DEBUG_ASSERTCRASH(count<10, ("calculateTerrainLOD") );
#endif

}


Real W3DDisplay::getAverageFPS()
{
	return m_averageFPS;
}

Real W3DDisplay::getCurrentFPS()
{
	return m_currentFPS;
}

Int W3DDisplay::getDisplayRefreshRate() const
{
#ifdef SAGE_USE_SDL3
	extern SDL_Window* TheSDL3Window;
	if (!TheSDL3Window)
		return 0;
	const SDL_DisplayID displayId = SDL_GetDisplayForWindow(TheSDL3Window);
	const SDL_DisplayMode* mode = displayId ? SDL_GetCurrentDisplayMode(displayId) : nullptr;
	if (mode && mode->refresh_rate > 0.0f)
		return static_cast<Int>(mode->refresh_rate + 0.5f);
#endif
	return 0;
}

Int W3DDisplay::getLastFrameDrawCalls()
{
	return Debug_Statistics::Get_Draw_Calls();
}

void W3DDisplay::updateLevelOfDetail()
{
	updateAverageFPS();
	if (TheGlobalData->m_enableDynamicLOD && TheGameLogic->getShowDynamicLOD())
	{
		DynamicGameLODLevel lod=TheGameLODManager->findDynamicLODLevel(m_averageFPS);
		TheGameLODManager->setDynamicLODLevel(lod);
	}
	else
	{
		TheGameLODManager->setDynamicLODLevel(DYNAMIC_GAME_LOD_VERY_HIGH);
	}

	if (TheGlobalData->m_terrainLOD == TERRAIN_LOD_AUTOMATIC && TheTerrainRenderObject)
	{
		calculateTerrainLOD();
	}
}

// W3DDisplay::update =========================================================
/** Update the client state of the W3D Display */
//=============================================================================
void W3DDisplay::update()
{
	Display::update();

	if (TheGlobalData->m_headless)
		return;

	// TheSuperHackers @bugfix The client updates have moved here from W3DDisplay::draw, so that
	// they also advance when the draw is skipped, for example when the window is minimized.

	Bool freezeTime = TheFramePacer->isTimeFrozen() || TheFramePacer->isGameHalted();

	if (!freezeTime && TheScriptEngine->isTimeFast())
	{
		/// @todo: I'm assuming the first view is our main 3D view.
		W3DView *primaryW3DView=(W3DView *)getFirstView();
		primaryW3DView->updateCameraMovements();  // Update camera motion effects.
		updateLevelOfDetail();
		return;
	}

	//update state of all the terrain tracks (fade, remove, etc.)
	if (TheGlobalData->m_loadScreenRender != TRUE)
	{
		if (TheTerrainTracksRenderObjClassSystem)
			TheTerrainTracksRenderObjClassSystem->update();
	}

	SyncClock::Update_Logic_Frame_Time(TheFramePacer->getLogicTimeStepMilliseconds());

	SyncClock::Sync(TheGameLogic->hasUpdated());

	// update all views of the world - recomputes data which will affect drawing
	if (DX8Wrapper::_Get_D3D_Device8() && (DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel()) == D3D_OK)
	{
		// Checking if we have the device before updating views because the heightmap crashes otherwise while
		// trying to refresh the visible terrain geometry.
		// TheSuperHackers @todo Remove the renderer dependency from the update.
		updateViews();
	}

	updateLevelOfDetail();
}

void W3DDisplay::prepareDraw()
{
	m_frozenCameraPass = FALSE;
	if (TheGlobalData->m_headless)
		return;

	const Bool freezeTime = TheFramePacer->isTimeFrozen() || TheFramePacer->isGameHalted();
	const Bool timeFast = TheScriptEngine ? TheScriptEngine->isTimeFast() : FALSE;
	m_preparedFreezeTime = freezeTime;
	m_preparedTimeFast = timeFast;
	if (!freezeTime && timeFast)
		return;

	TextureClass::Init_Pending_On_Main_Thread();

	SnowManager::prepareDrawSnapshot();
	W3DStatusCircle::prepareDraw();

	if (TheGameClient)
	{
		const RGBColor scale = TheGameClient->getScriptWorldLight(TheGameClient->getFrame());
		if (scale.red != m_worldLightScale.red || scale.green != m_worldLightScale.green || scale.blue != m_worldLightScale.blue)
		{
			m_worldLightScale = scale;
			refreshWorldLightColors(TheGlobalData->m_timeOfDay);
		}
	}

	if (TheTacticalView)
	{
		m_preparedShadowCameraPos = TheTacticalView->getPosition();
		m_hasPreparedShadowCameraPos = TRUE;
	}
	else
	{
		m_hasPreparedShadowCameraPos = FALSE;
	}
	m_hasPreparedLogicFrame = (TheGameLogic != nullptr);
	m_preparedLogicFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	m_preparedGamePaused = TheGameLogic ? TheGameLogic->isGamePaused() : FALSE;
	m_preparedInReplayGame = TheGameLogic ? TheGameLogic->isInReplayGame() : FALSE;
#ifdef SAGE_USE_SDL3
	{
		extern SDL_Window* TheSDL3Window;
		if (TheSDL3Window)
			SDL_GetWindowSizeInPixels(TheSDL3Window, &m_preparedTargetWidth, &m_preparedTargetHeight);
		Require_Hidden_Windows("frame");
	}
#endif
	if (TheRetailTerrainShadow)
		TheRetailTerrainShadow->setPreparedFrame(m_preparedLogicFrame);

	if (m_drawCinematicText && TheDisplayStringManager)
	{
		if (!m_cinematicDisplayString)
			m_cinematicDisplayString = TheDisplayStringManager->newDisplayString();
		if (m_cinematicDisplayString)
		{
			const Int wordWrapWidth = static_cast<Int>(getWidth()) - 20;
			m_cinematicDisplayString->setWordWrap(wordWrapWidth);
			m_cinematicDisplayString->setWordWrapCentered(TRUE);
			UnicodeString text;
			text.translate(m_cinematicText);
			m_cinematicDisplayString->setText(text);
			m_cinematicDisplayString->setFont(m_cinematicFont);
		}
	}

	if (TheGlobalData->m_loadScreenRender != TRUE && TheTerrainRenderObject)
		TheTerrainRenderObject->updateTrees(ClientTime::logicTimeScale(TheFramePacer->getActualLogicTimeScaleOverFpsRatio()));

	for (View *view = m_viewList; view; view = getNextView(view))
		view->snapshotRenderCamera();

	if (TheGlobalData->m_loadScreenRender == TRUE || !TheTerrainRenderObject || !TheTerrainRenderObject->getMap())
		return;

#ifdef DIRTY_CONDITION_FLAGS
	if (TheTacticalView->getTimeMultiplier() <= 1)
	{
		const StDrawableDirtyStuffLocker applyPendingModelStates;
	}
#endif

	const ScopedMapperClockDeferral deferMapperClocks;
	if (m_3DScene)
	{
		W3DView *primaryW3DView = static_cast<W3DView *>(TheTacticalView);
		m_3DScene->prepareDraw(TheTacticalView ? static_cast<UnsignedInt>(TheTacticalView->getCameraLock()) : 0u,
			primaryW3DView ? primaryW3DView->get3DCamera() : nullptr);
		if (TheGlobalData->m_retailShadowMapping &&
			TheTerrainRenderObject && TheTerrainRenderObject->getMap() && m_hasPreparedShadowCameraPos)
		{
			if (!TheRetailTerrainShadow)
				TheRetailTerrainShadow = NEW RetailTerrainShadow;
			TheRetailTerrainShadow->setPreparedFrame(m_preparedLogicFrame);
			TheRetailTerrainShadow->prepareCasters(*m_3DScene,
				primaryW3DView ? primaryW3DView->getRender3DCamera() : nullptr,
				Vector3(m_preparedShadowCameraPos.x, m_preparedShadowCameraPos.y, m_preparedShadowCameraPos.z));
		}
	}
	if (m_layerFrame && m_3DScene && TheGameLogic)
	{
		m_layerFrame->Set_Samples(static_cast<std::uint32_t>(WW3D::Get_MSAA_Mode()));
		m_layerFrame->Prewarm_Effects();
		m_layerFrame->Buffers().Prewarm_Map_Meshes(*m_3DScene, TheGameLogic->getFrame());
		auto added = m_3DScene->takeAddedForPrewarm();
		if (!added.empty())
		{
			m_layerFrame->Prewarm_Scene_Additions(added);
			for (RenderObjClass *object : added)
				REF_PTR_RELEASE(object);
		}
	}
	TheTerrainRenderObject->prepareDraw();
	if (m_layerFrame && TheGameLogic)
		if (auto *terrain = m_layerFrame->Terrain())
			terrain->Prewarm_Map(*TheTerrainRenderObject, TheGameLogic->getFrame());
	if (TheWaterRenderObj)
	{
		TheWaterRenderObj->prepareRetailWater();
		if (m_renderThread && m_renderThread->isRunning())
		{
			W3DView *primaryW3DView = static_cast<W3DView *>(TheTacticalView);
			TheWaterRenderObj->prepareReflectionObjects(primaryW3DView ? primaryW3DView->getRender3DCamera() : nullptr);
		}
	}
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->prepareDraw();
	if (TheParticleSystemManager)
	{
		auto &particles = *static_cast<W3DParticleSystemManager *>(TheParticleSystemManager);
		particles.setMotionLayer(m_layerFrame.get());
		TheParticleSystemManager->DRAW();
		particles.prepareDraw();
	}
	RetailFX::prepareRetailMeshPasses();
	W3DBuffDraw::prepareDraw(rts::getObservedOrLocalPlayerIndex_Safe());
	if (TheW3DPostProcess)
		TheW3DPostProcess->prepareRetailLookup();
}

//=============================================================================
void W3DDisplay::prepare2D()
{
	if (TheGlobalData->m_headless)
		return;
	applyTestRenderSize();
	clearPrepared2D();
	if (m_layerInterface)
		m_layerInterface->Reset_Cursor_Capture();

	if (!m_frozenCameraPass)
		m_preparedLetterBoxNow = timeGetTime();

	if (m_debugDisplayCallback == StatDebugDisplay
#if defined(RTS_DEBUG)
		|| TheGlobalData->m_benchmarkTimer > 0
#endif
	)
	{
		gatherDebugStats();
	}
#ifdef EXTENDED_STATS
	else
	{
		DX8Wrapper::stats.m_showingStats = false;
	}
#endif

	if (TheGlobalData->m_loadScreenRender != TRUE)
	{
		for (View *view = m_viewList; view; view = getNextView(view))
			view->prepareOverlay2D();
	}

	{
		const ScopedRender2DRecorder recorder(&m_interface2DCommands);
		m_recordingVideoSources = TRUE;

		if (TheInGameUI)
			TheInGameUI->DRAW();

		if (TheMouse && (TheGlobalData->m_loadScreenRender == TRUE || !UiTest::isActive()))
		{
			TheMouse->DRAW();
			static const bool forceInFrameCursor = std::getenv("GENERALSX_LAYER_INFRAME_CURSOR") != nullptr;
			const bool captureLayerCursor = forceInFrameCursor ||
				(TheGameLogic && PictureDump::Wanted(TheGameLogic->getFrame()));
			if (TheGlobalData->m_loadScreenRender != TRUE && m_layerInterface && captureLayerCursor)
				m_layerInterface->Capture_Cursor(*TheMouse);
		}

		if (TheGlobalData->m_loadScreenRender != TRUE)
		{
			if (m_videoStream && m_videoBuffer)
				drawScaledVideoBuffer(m_videoBuffer, m_videoStream);

			renderLetterBox(m_preparedLetterBoxNow);

			if (m_drawCinematicText && m_cinematicDisplayString)
			{
				Color color = GameMakeColor(255, 255, 255, 255);
				Color backColor = GameMakeColor(0, 0, 0, 0);
				Int height = TheDisplay->getHeight() * .9;

				Int width;
				if (m_cinematicDisplayString->getWidth() > TheDisplay->getWidth())
					width = 20;
				else
					width = (TheDisplay->getWidth() - m_cinematicDisplayString->getWidth()) / 2;
				m_cinematicDisplayString->draw(width, height, color, backColor);
			}

			if (m_debugDisplayCallback)
				drawCurrentDebugDisplay();

#if defined(RTS_DEBUG)
			if (TheGlobalData->m_benchmarkTimer > 0)
				drawFPSStats();
			if (TheGlobalData->m_debugShowGraphicalFramerate)
				drawFramerateBar();
#endif
		}

		m_recordingVideoSources = FALSE;
	}

	m_hasPrepared2D = TRUE;
}

void W3DDisplay::finishDraw()
{
	if (TheGlobalData->m_headless)
		return;
#ifdef SAGE_USE_SDL3
	if (m_layerInterface)
	{
		const bool hide = !TextureAudit::Hidden() && m_layerInterface->Cursor_Drawn();
		if (hide && SDL_CursorVisible())
			m_layerCursorHidden = SDL_HideCursor();
		else if (!hide && m_layerCursorHidden)
			m_layerCursorHidden = !SDL_ShowCursor();
	}
#endif
}

void W3DDisplay::waitForDraw()
{
	if (m_renderThread && m_renderThread->isRunning())
	{
		const auto waitStart = std::chrono::steady_clock::now();
		m_renderThread->waitForDraw();
		const std::int64_t waited = std::chrono::duration_cast<std::chrono::microseconds>(
			std::chrono::steady_clock::now() - waitStart).count();
		m_mainWaitMicroseconds.fetch_add(waited, std::memory_order_relaxed);
		if (RetailLogicBenchmark::active())
			RetailLogicBenchmark::recordMainWaitNs(static_cast<std::uint64_t>(waited) * 1000u);
		if (m_minimizeRestoreFrame != 0)
			m_minimizeMainWaitMaxMs = std::max(m_minimizeMainWaitMaxMs, waited / 1000.0);
	}
	m_frameInFlight = FALSE;
	for (View *view = m_viewList; view; view = getNextView(view))
		view->clearRenderCamera();
	RefCountClass::Drain_Deferred_Deletes();
	DX8Wrapper::Flush_Deferred_Resource_Releases();
	static const Bool logLateTextureInit = std::getenv("GENERALSX_TEST_LATE_TEXTURE_INIT") != nullptr;
	const unsigned lateTextureInits = TextureClass::Take_Late_Init_Count();
	if (logLateTextureInit && lateTextureInits > 0)
	{
		const UnsignedInt frame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		std::fprintf(stderr, "TEST late-texture-init frame=%u count=%u\n", frame, lateTextureInits);
		std::fflush(stderr);
	}
	RT_ACCESS_PHASE_SCOPE(RTAccessPhase::ClientUpdate);
	if (m_3DScene)
		m_3DScene->flushPendingSceneOps();
	if (TheW3DProjectedShadowManager)
		TheW3DProjectedShadowManager->flushPendingShadowOps();
	if (TheW3DVolumetricShadowManager)
		TheW3DVolumetricShadowManager->flushPendingShadowOps();
	W3DModelDraw::flushPendingTransforms();
}

void W3DDisplay::quiesceRenderThread()
{
	if (m_renderQuiesceDepth == 0)
	{
		m_quiesceCount.fetch_add(1, std::memory_order_relaxed);
		waitForDraw();
	}
	++m_renderQuiesceDepth;
}

void W3DDisplay::resumeRenderThread()
{
	if (m_renderQuiesceDepth > 0)
		--m_renderQuiesceDepth;
}

void W3DDisplay::runMinimizeTest()
{
#ifdef SAGE_USE_SDL3
	static const UnsignedInt minimizeAt = []
	{
		const char *value = std::getenv("GENERALSX_TEST_MINIMIZE_AT");
		return value ? static_cast<UnsignedInt>(std::strtoul(value, nullptr, 10)) : 0u;
	}();
	extern SDL_Window* TheSDL3Window;
	if (minimizeAt == 0 || !TheSDL3Window || !TheGameLogic)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	if (m_minimizeRestoreFrame == 0 && frame == minimizeAt)
	{
		m_minimizeRestoreFrame = frame + 60;
		m_minimizeSkippedBase = m_skippedFrames.load(std::memory_order_relaxed);
		m_minimizeMainWaitMaxMs = 0.0;
		SDL_MinimizeWindow(TheSDL3Window);
	}
	else if (m_minimizeRestoreFrame != 0 && frame >= m_minimizeRestoreFrame)
	{
		SDL_RestoreWindow(TheSDL3Window);
		std::fprintf(stderr, "TEST minimized skipped=%u main_wait_max_ms=%.1f\n",
			m_skippedFrames.load(std::memory_order_relaxed) - m_minimizeSkippedBase, m_minimizeMainWaitMaxMs);
		std::fflush(stderr);
		m_minimizeRestoreFrame = 0;
	}
#endif
}

void W3DDisplay::processWindowResize()
{
#ifdef SAGE_USE_SDL3
	extern SDL_Window* TheSDL3Window;
	runMinimizeTest();
	Int width = 0;
	Int height = 0;
	if (TheSDL3Window)
	{
		if (m_layerFrame)
			m_layerFrame->Device().Set_Window_Minimized((SDL_GetWindowFlags(TheSDL3Window) & SDL_WINDOW_MINIMIZED) != 0);
		SDL_GetWindowSizeInPixels(TheSDL3Window, &width, &height);
	}
	if (width == m_resizedWindowWidth && height == m_resizedWindowHeight && !DX8Wrapper::Pillarbox_Resize_Needed())
		return;
	RenderThreadQuiesceScope quiesce(this);
	m_resizedWindowWidth = width;
	m_resizedWindowHeight = height;
	DX8Wrapper::Pillarbox_Process_Resize();
	m_preparedTargetWidth = width;
	m_preparedTargetHeight = height;
	if (m_layerFrame && m_preparedTargetWidth > 0 && m_preparedTargetHeight > 0)
		m_layerFrame->Resize_Backbuffer(m_preparedTargetWidth, m_preparedTargetHeight);
#else
	RenderThreadQuiesceScope quiesce(this);
	DX8Wrapper::Pillarbox_Process_Resize();
#endif
}

Bool W3DDisplay::prepareFrozenCameraPass()
{
	if (!(TheFramePacer->isTimeFrozen() || TheFramePacer->isGameHalted()) ||
		TheScriptEngine->isTimeFrozenDebug() || TheScriptEngine->isTimeFrozenScript() ||
		TheGameLogic->isGamePaused() || TheTacticalView->isCameraMovementFinished())
		return FALSE;

	waitForDraw();
	m_frozenCameraPass = FALSE;
	m_preparedFreezeTime = TRUE;
	m_preparedTimeFast = TheScriptEngine ? TheScriptEngine->isTimeFast() : FALSE;
	W3DStatusCircle::prepareDraw();
	if (!m_passDrawn)
		return FALSE;

	if (DX8Wrapper::_Get_D3D_Device8() && DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel() == D3D_OK)
		updateViews();
	if (TheTacticalView)
	{
		m_preparedShadowCameraPos = TheTacticalView->getPosition();
		m_hasPreparedShadowCameraPos = TRUE;
	}
	else
	{
		m_hasPreparedShadowCameraPos = FALSE;
	}
	m_hasPreparedLogicFrame = (TheGameLogic != nullptr);
	m_preparedLogicFrame = TheGameLogic ? TheGameLogic->getFrame() : 0u;
	m_preparedGamePaused = TheGameLogic ? TheGameLogic->isGamePaused() : FALSE;
	m_preparedInReplayGame = TheGameLogic ? TheGameLogic->isInReplayGame() : FALSE;
#ifdef SAGE_USE_SDL3
	{
		extern SDL_Window* TheSDL3Window;
		if (TheSDL3Window)
			SDL_GetWindowSizeInPixels(TheSDL3Window, &m_preparedTargetWidth, &m_preparedTargetHeight);
		Require_Hidden_Windows("frame");
	}
#endif
	if (TheRetailTerrainShadow)
		TheRetailTerrainShadow->setPreparedFrame(m_preparedLogicFrame);
	for (View *view = m_viewList; view; view = getNextView(view))
		view->snapshotRenderCamera();
	if (TheGlobalData->m_retailShadowMapping &&
		TheTerrainRenderObject && TheTerrainRenderObject->getMap() && m_3DScene && m_hasPreparedShadowCameraPos)
	{
		if (!TheRetailTerrainShadow)
			TheRetailTerrainShadow = NEW RetailTerrainShadow;
		TheRetailTerrainShadow->setPreparedFrame(m_preparedLogicFrame);
		W3DView *primaryW3DView = static_cast<W3DView *>(TheTacticalView);
		TheRetailTerrainShadow->prepareCasters(*m_3DScene,
			primaryW3DView ? primaryW3DView->getRender3DCamera() : nullptr,
			Vector3(m_preparedShadowCameraPos.x, m_preparedShadowCameraPos.y, m_preparedShadowCameraPos.z));
	}
	if (TheWaterRenderObj && m_renderThread && m_renderThread->isRunning())
	{
		W3DView *primaryW3DView = static_cast<W3DView *>(TheTacticalView);
		TheWaterRenderObj->prepareReflectionObjects(primaryW3DView ? primaryW3DView->getRender3DCamera() : nullptr);
	}
	m_frozenCameraPass = TRUE;
	return TRUE;
}

void W3DDisplay::step()
{
	stepViews();
}

//DECLARE_PERF_TIMER(BigAssRenderLoop)

// W3DDisplay::draw ===========================================================
/** Draw the entire W3D Display */
//=============================================================================
//DECLARE_PERF_TIMER(W3DDisplay_draw)
static AsciiString findAssetSmokeObjectModel(const char* name)
{
	const ThingTemplate* object = TheThingFactory ? TheThingFactory->findTemplate(name, FALSE) : nullptr;
	if (!object)
		return {};

	const ModuleInfo& modules = object->getDrawModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		const ModuleData* module = modules.getNthData(i);
		const auto* draw = module ? module->getAsW3DModelDrawModuleData() : nullptr;
		const auto* state = draw ? draw->findBestInfo(ModelConditionFlags()) : nullptr;
		if (state && state->m_modelName.isNotEmpty() && state->m_modelName.compareNoCase("NONE") != 0)
			return state->m_modelName;
	}
	return {};
}

static const W3DFloorDrawModuleData* findAssetSmokeFloor(const char* name, const char* tag)
{
	const ThingTemplate* object = TheThingFactory ? TheThingFactory->findTemplate(name, FALSE) : nullptr;
	if (!object)
		return nullptr;

	const ModuleInfo& modules = object->getDrawModuleInfo();
	for (Int i = 0; i < modules.getCount(); ++i)
	{
		if (modules.getNthName(i) == "W3DFloorDraw" && modules.getNthTag(i).compareNoCase(tag) == 0)
			return static_cast<const W3DFloorDrawModuleData*>(modules.getNthData(i));
	}
	return nullptr;
}

static Bool poseAssetSmokeModel(WW3DAssetManager& assets, RenderObjClass& model, const char* animation)
{
	const HTreeClass* tree = model.Get_HTree();
	if (!tree)
		return FALSE;

	std::string name = animation;

	HAnimClass* motion = assets.Get_HAnim(name.c_str());
	if (!motion)
		return FALSE;

	const char* value = std::getenv("GENERALSX_ASSET_SMOKE_FRAME");
	char* end = nullptr;
	const Real frame = value ? std::strtof(value, &end) : 0.0f;
	const Bool valid = (!value || (end != value && *end == '\0')) &&
		std::isfinite(frame) && frame >= 0.0f && frame <= motion->Get_Num_Frames() - 1 &&
		strcasecmp(tree->Get_Name(), motion->Get_HName()) == 0 &&
		tree->Num_Pivots() == motion->Get_Num_Pivots();
	if (valid)
	{
		model.Set_Animation(motion, frame, RenderObjClass::ANIM_MODE_MANUAL);
		fprintf(stderr, "Asset smoke: animation '%s', frame %.3f of %d\n",
			name.c_str(), frame, motion->Get_Num_Frames());
		fflush(stderr);
	}
	motion->Release_Ref();
	return valid;
}

struct AssetSmokePart
{
	AsciiString model;
	Vector3 offset;
	const W3DFloorDrawModuleData* floor = nullptr;
	const W3DTreeDrawModuleData* tree = nullptr;
};

static std::vector<AssetSmokePart> findAssetSmokeHordeParts(const char* name)
{
	std::vector<AssetSmokePart> parts;
	const ThingTemplate* object = TheThingFactory ? TheThingFactory->findTemplate(name, FALSE) : nullptr;
	if (!object)
		return parts;

	const ModuleInfo& behaviors = object->getBehaviorModuleInfo();
	for (Int i = 0; i < behaviors.getCount() && parts.empty(); ++i)
	{
		const ModuleData* module = behaviors.getNthData(i);
		const HordeLayout* layout = module ? module->getAsHordeLayout() : nullptr;
		if (!layout)
			continue;
		for (const HordeMemberSlot& member : layout->initialMembers(layout->capacity()))
		{
			const std::string& memberName = layout->payloads()[member.payload].name;
			const AsciiString model = findAssetSmokeObjectModel(memberName.c_str());
			HordePoint position;
			if (member.slot >= 0)
				position = layout->slots()[member.slot].position;
			fprintf(stderr, "Asset smoke: horde '%s' member '%s' slot %d at (%.1f, %.1f) model '%s'\n",
				name, memberName.c_str(), member.slot, position.x, position.y, model.str());
			if (model.isNotEmpty())
				parts.push_back({ model, Vector3(position.x, position.y, 0.0f) });
		}
	}
	fflush(stderr);
	return parts;
}

static Bool beginAssetSmokeLayer(W3DLayerFrame* layer, Int width, Int height)
{
	if (!layer)
		return FALSE;
	layer->Begin();
	return layer->Begin_Mesh_Scene(width, height, 0);
}

static void drawAssetSmokeLayer(W3DLayerFrame* layer, Bool meshScene, Int width, Int height)
{
	if (!layer)
		return;
	if (meshScene)
		layer->End_Mesh_Scene(0);
	layer->Draw(width, height, width, height, true, nullptr);
	layer->Abandon();
}

static Bool drawAssetSmokeParts(W3DAssetManager& assets, const std::vector<AssetSmokePart>& parts, W3DLayerFrame* layer,
	Int width, Int height)
{
	const Real aspect = static_cast<Real>(width) / height;
	std::vector<RenderObjClass*> models;
	const auto release = [&models]()
	{
		for (RenderObjClass* model : models)
			model->Release_Ref();
	};
	const char* animation = std::getenv("GENERALSX_ASSET_SMOKE_ANIMATION");
	AABoxClass bounds;
	for (const AssetSmokePart& part : parts)
	{
		RenderObjClass* model = part.floor ? part.floor->createModel(assets, 1.0f, TheGlobalData->m_weather) : assets.Create_Render_Obj(part.model.str());
		if (part.tree && model && model->Class_ID() == RenderObjClass::CLASSID_MESH)
		{
			const TextureClass* texture = static_cast<MeshClass*>(model)->Peek_Model()->Peek_Texture(0);
			if (texture && part.tree->m_textureName.isNotEmpty() &&
				part.tree->m_textureName.compareNoCase(texture->Get_Texture_Name().str()) != 0)
			{
				RenderObjClass* variant = assets.Create_Render_Obj(part.model.str(), 1.0f, 0,
					texture->Get_Texture_Name().str(), part.tree->m_textureName.str());
				if (variant)
				{
					model->Release_Ref();
					model = variant;
				}
			}
		}
		if (!model)
		{
			fprintf(stderr, "Asset smoke: cannot create W3D model '%s'\n", part.model.str());
			continue;
		}
		if (animation && *animation && !poseAssetSmokeModel(assets, *model, animation))
		{
			fprintf(stderr, "Asset smoke: cannot pose model '%s' with animation '%s'\n", part.model.str(), animation);
			fflush(stderr);
			model->Release_Ref();
			release();
			return FALSE;
		}
		model->Set_Position(part.offset);
		model->Update_Sub_Object_Transforms();
		AABoxClass box = model->Get_Bounding_Box();
		for (Int index = 0; index < model->Get_Num_Sub_Objects(); ++index)
		{
			RenderObjClass* child = model->Get_Sub_Object(index);
			box.Add_Box(child->Get_Bounding_Box());
			child->Release_Ref();
		}
		if (models.empty())
			bounds = box;
		else
			bounds.Add_Box(box);
		models.push_back(model);
	}
	fflush(stderr);
	if (models.empty())
		return FALSE;

	const Real radius = bounds.Extent.Length();
	if (!(radius > 0.0f) || !std::isfinite(radius))
	{
		fprintf(stderr, "Asset smoke: model '%s' has invalid bounds\n", parts.front().model.str());
		fflush(stderr);
		release();
		return FALSE;
	}

	const Vector3 origin(0.0f, 0.0f, 0.0f);
	for (RenderObjClass* model : models)
		model->Set_Position(model->Get_Position() - bounds.Center);
	CameraClass camera;
	Matrix3D cameraTransform;
	cameraTransform.Look_At(Vector3(2.0f, -2.6f, 1.4f) * radius, origin, 0.0f);
	camera.Set_Transform(cameraTransform);
	camera.Set_Projection_Type(CameraClass::ORTHO);
	const Real halfHeight = radius * 1.35f;
	const Real halfWidth = halfHeight * aspect;
	camera.Set_View_Plane(Vector2(-halfWidth, -halfHeight), Vector2(halfWidth, halfHeight));
	camera.Set_Clip_Planes(radius * 0.05f, radius * 10.0f);

	LightClass light(LightClass::DIRECTIONAL);
	light.Set_Transform(cameraTransform);
	light.Set_Diffuse(Vector3(0.65f, 0.65f, 0.65f));
	LightEnvironmentClass lighting;
	lighting.Reset(origin, Vector3(0.45f, 0.45f, 0.45f));
	lighting.Add_Light(light);
	lighting.Pre_Render_Update(cameraTransform);

	const Bool meshScene = beginAssetSmokeLayer(layer, width, height);
	const Bool rendered = WW3D::Begin_Render(true, true, Vector3(0.10f, 0.13f, 0.17f)) == WW3D_ERROR_OK;
	if (rendered)
	{
		RenderInfoClass renderInfo(camera);
		renderInfo.light_environment = &lighting;
		for (RenderObjClass* model : models)
			WW3D::Render(*model, renderInfo);
		WW3D::End_Render(false);
		fprintf(stderr, "Asset smoke: completed a render pass for '%s' (%d models, radius %.2f)\n",
			parts.front().model.str(), static_cast<Int>(models.size()), radius);
		fflush(stderr);
		W3D_TakeCompressedScreenshot(SCREENSHOT_PNG, DEFAULT_JPEG_QUALITY, true);
	}
	drawAssetSmokeLayer(layer, meshScene, width, height);
	release();
	return rendered;
}

static Bool drawAssetSmokeTerrain(AsciiString filename, W3DLayerFrame* layer, Int width, Int height)
{
	const Real aspect = static_cast<Real>(width) / height;
	const char* vegetation = std::getenv("GENERALSX_ASSET_SMOKE_VEGETATION");
	if (vegetation)
	{
		CachedFileInputStream stream;
		if (!stream.open(filename))
			return false;
		WorldHeightMap* logicalMap = NEW WorldHeightMap(&stream, TRUE);
		logicalMap->Release_Ref();
	}
	if (!TheTerrainVisual || !TheTerrainVisual->load(filename) || !TheTerrainRenderObject)
		return false;
	const WorldHeightMap *map = TheTerrainRenderObject->getMap();
	if (!map)
		return false;
	if (vegetation)
	{
		for (MapObject* object = MapObject::getFirstMapObject(); object; object = object->getNext())
		{
			const ThingTemplate* thing = object->getThingTemplate();
			if (!thing || object->getFlag(FLAG_BRIDGE_FLAGS) || object->getFlag(FLAG_ROAD_FLAGS))
				continue;
			Coord3D position = *object->getLocation();
			position.z += TheTerrainRenderObject->getHeightMapHeight(position.x, position.y, nullptr);
			TheTerrainVisual->placeMapVegetation(*thing, *object->getProperties(), position, normalizeAngle(object->getAngle()));
		}
	}

	Vector3 pivot((map->getXExtent() - 2 * map->getBorderSizeInline()) * MAP_XY_FACTOR * 0.5f,
		(map->getYExtent() - 2 * map->getBorderSizeInline()) * MAP_XY_FACTOR * 0.5f, 100.0f);
	if (vegetation)
	{
		Real x, y;
		if (std::sscanf(vegetation, "%f,%f", &x, &y) == 2 && std::isfinite(x) && std::isfinite(y))
		{
			pivot.X = x;
			pivot.Y = y;
			pivot.Z = TheTerrainRenderObject->getHeightMapHeight(x, y, nullptr);
		}
	}
	CameraClass camera;
	Matrix3D transform;
	transform.Look_At(pivot + Vector3(140.0f, -280.0f, 700.0f), pivot, 0.0f);
	camera.Set_Transform(transform);
	camera.Set_User_Data(W3DDisplay::m_3DScene);
	camera.Set_View_Plane(Vector2(-0.55f * aspect, -0.55f), Vector2(0.55f * aspect, 0.55f));
	camera.Set_Clip_Planes(5.0f, 2500.0f);
	TheTerrainRenderObject->updateCenter(&camera, &pivot, nullptr);
	if (vegetation || !map->getStandingWater().empty())
	{
		if (W3DShroud *shroud = TheTerrainRenderObject->getShroud())
		{
			shroud->fillShroudData(TheGlobalData->m_clearAlpha);
			shroud->setBorderShroudLevel(TheGlobalData->m_clearAlpha);
			shroud->prepareDraw();
			shroud->render(&camera);
		}
	}

	const Bool meshScene = beginAssetSmokeLayer(layer, width, height);
	if (WW3D::Begin_Render(true, true, Vector3(0.1f, 0.13f, 0.17f)) != WW3D_ERROR_OK)
	{
		if (layer)
			layer->Abandon();
		return false;
	}
	RenderInfoClass renderInfo(camera);
	WW3D::Render(*TheTerrainRenderObject, renderInfo);
	if (TheWaterRenderObj && !map->getStandingWater().empty())
		WW3D::Render(*TheWaterRenderObj, renderInfo);
	if (vegetation)
		TheTerrainRenderObject->renderTrees(&camera);
	WW3D::End_Render(false);
	std::fprintf(stderr, "Asset smoke: rendered terrain from '%s'\n", filename.str());
	std::fflush(stderr);
	W3D_TakeCompressedScreenshot(SCREENSHOT_PNG, DEFAULT_JPEG_QUALITY, true);
	drawAssetSmokeLayer(layer, meshScene, width, height);
	return true;
}

using AssetSmokeTextures = std::vector<std::pair<std::string, std::string>>;

static void collectAssetSmokeTextures(RenderObjClass& object, const char* phase, const char* instance,
	AssetSmokeTextures& textures)
{
	if (object.Class_ID() == RenderObjClass::CLASSID_MESH)
	{
		MaterialInfoClass* material = object.Get_Material_Info();
		for (Int i = 0; i < material->Texture_Count(); ++i)
		{
			const TextureClass* texture = material->Peek_Texture(i);
			const char* name = texture ? texture->Get_Texture_Name().str() : "";
			std::fprintf(stderr, "Texture swap %s %s %s [%d] %s\n", phase, instance, object.Get_Name(), i, name);
			textures.emplace_back(object.Get_Name(), name);
		}
		material->Release_Ref();
	}
	for (Int i = 0; i < object.Get_Num_Sub_Objects(); ++i)
	{
		RenderObjClass* child = object.Get_Sub_Object(i);
		collectAssetSmokeTextures(*child, phase, instance, textures);
		child->Release_Ref();
	}
}

static Bool checkAssetSmokeTextureSwap(W3DAssetManager& assets, const char* model, const char* original,
	const char* replacement)
{
	RenderObjClass* first = assets.Create_Render_Obj(model);
	RenderObjClass* second = assets.Create_Render_Obj(model);
	if (!first || !second)
	{
		REF_PTR_RELEASE(first);
		REF_PTR_RELEASE(second);
		return FALSE;
	}

	const auto textures = [](RenderObjClass& object, const char* phase, const char* instance)
	{
		AssetSmokeTextures result;
		collectAssetSmokeTextures(object, phase, instance, result);
		return result;
	};
	const auto before = textures(*first, "before", "first");
	const auto secondBefore = textures(*second, "before", "second");
	auto expected = before;
	for (auto& entry : expected)
		if (strcasecmp(entry.second.c_str(), original) == 0)
			entry.second = replacement;

	assets.replaceInstanceTextures(first, {{original, replacement}});
	const auto swapped = textures(*first, "swapped", "first");
	const auto secondSwapped = textures(*second, "swapped", "second");
	RenderObjClass* later = assets.Create_Render_Obj(model);
	const auto laterSwapped = later ? textures(*later, "swapped", "later") : AssetSmokeTextures();
	assets.replaceInstanceTextures(first, {{replacement, original}});
	const auto restored = textures(*first, "restored", "first");
	const auto secondRestored = textures(*second, "restored", "second");
	REF_PTR_RELEASE(later);
	first->Release_Ref();
	second->Release_Ref();

	return before == secondBefore && before != expected && swapped == expected &&
		secondSwapped == before && laterSwapped == before && restored == before && secondRestored == before;
}

void W3DDisplay::applyTestRenderSize()
{
	struct Change
	{
		UnsignedInt frame;
		UnsignedInt width;
		UnsignedInt height;
	};
	static std::vector<Change> changes;
	static bool parsed = false;
	if (!parsed)
	{
		parsed = true;
		const char *value = std::getenv("GENERALSX_TEST_RENDER_SIZE");
		while (value != nullptr && *value != '\0')
		{
			Change change{};
			if (std::sscanf(value, "%u:%ux%u", &change.frame, &change.width, &change.height) == 3 && change.width != 0 &&
				change.height != 0)
				changes.push_back(change);
			value = std::strchr(value, ',');
			if (value != nullptr)
				++value;
		}
	}
	if (changes.empty() || TheGameLogic == nullptr)
		return;
	const UnsignedInt frame = TheGameLogic->getFrame();
	for (auto change = changes.begin(); change != changes.end(); ++change)
	{
		if (change->frame != frame)
			continue;
		const Bool changed = setRenderSize(change->width, change->height);
		std::fprintf(stderr, "TEST render-size frame=%u size=%ux%u changed=%d\n", frame, change->width, change->height,
			changed ? 1 : 0);
		changes.erase(change);
		return;
	}
}

void W3DDisplay::traceAssetLoads()
{
	static const bool trace = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr;
	if (!trace)
		return;
	static auto lastDraw = std::chrono::steady_clock::now();
	const auto now = std::chrono::steady_clock::now();
	const double frameMs = std::chrono::duration<double, std::milli>(now - lastDraw).count();
	lastDraw = now;
	const LoadTimes loads = LoadTimeScope::Take();
	if (loads.total() < 1.0 && frameMs < 100.0)
		return;
	std::fprintf(stderr, "TEST asset-load frame=%u main_frame_ms=%.1f texture_ms=%.1f model_ms=%.1f anim_ms=%.1f\n",
		TheGameLogic ? TheGameLogic->getFrame() : 0u, frameMs, loads.textureMs, loads.modelMs, loads.animationMs);
}

void W3DDisplay::draw()
{
	traceAssetLoads();
	const Bool drawsScene = m_hasPreparedLogicFrame
		&& TheGlobalData->m_loadScreenRender != TRUE
		&& !(m_preparedTimeFast && !m_preparedFreezeTime);
	m_preparedUiTestCapture = drawsScene ? UiTest::capturePath(m_preparedLogicFrame) : nullptr;
	if (m_renderThread && m_renderThread->isRunning() && !isRenderThreadQuiesced())
	{
		m_frameInFlight = TRUE;
		m_renderThread->submitFrame();
		if (m_preparedUiTestCapture != nullptr)
			waitForDraw();
		return;
	}
	drawFrame();
	if (!isRenderThreadQuiesced())
		m_frameInFlight = TRUE;
}

void W3DDisplay::drawFrame()
{
	const Bool frozenCameraPass = m_frozenCameraPass;
	m_passDrawn = FALSE;

	extern HWND ApplicationHWnd;
	if (ApplicationHWnd && ::IsIconic(ApplicationHWnd)) {
		return;
	}

	if (TheGlobalData->m_headless)
		return;
	const UnsignedInt logicFrame = m_preparedLogicFrame;
#ifdef SAGE_USE_SDL3
	if (m_layerFrame && m_hasPreparedLogicFrame)
	{
		m_layerFrame->Textures().Set_Frame(logicFrame);
		m_layerFrame->Buffers().Set_Frame(logicFrame);
	}
#endif
	applyTestRenderSize();
	const DrawFileCheck::Scope drawFiles(TheGlobalData->m_loadScreenRender != TRUE);
	if (TheGlobalData->m_loadScreenRender != TRUE && m_hasPreparedLogicFrame)
	{
		DX8Wrapper::State_Snapshot_Frame(logicFrame);
		DX8Wrapper::Draw_List_Frame(logicFrame);
		DX8Wrapper::Draw_List_Label("world");
		if (FixedFunctionCapture::Enabled())
			FixedFunctionCapture::Set_Frame(logicFrame);
	}

	if (std::getenv("GENERALSX_ASSET_SMOKE") && std::getenv("GENERALSX_ASSET_SMOKE_TERRAIN") &&
		TheGlobalData->m_initialFile.isNotEmpty())
	{
		TheGameEngine->setQuitting(drawAssetSmokeTerrain(TheGlobalData->m_initialFile, m_layerFrame.get(),
			getWidth(), getHeight()));
		return;
	}

	static const char* smokeModel = std::getenv("GENERALSX_ASSET_SMOKE")
		? std::getenv("GENERALSX_ASSET_SMOKE_MODEL") : nullptr;
	if (smokeModel && *smokeModel && TheGlobalData->m_initialFile.isEmpty())
	{
		const char* original = std::getenv("GENERALSX_ASSET_SMOKE_TEXTURE_FROM");
		const char* replacement = std::getenv("GENERALSX_ASSET_SMOKE_TEXTURE_TO");
		if (original && *original && replacement && *replacement)
		{
			const Bool passed = checkAssetSmokeTextureSwap(*m_assetManager, smokeModel, original, replacement);
			std::fprintf(stderr, "Texture swap result %s\n", passed ? "PASS" : "FAIL");
			std::fflush(stderr);
			TheGameEngine->setQuitting(TRUE);
			return;
		}
	}
	static const char* smokeObject = std::getenv("GENERALSX_ASSET_SMOKE")
		? std::getenv("GENERALSX_ASSET_SMOKE_OBJECT") : nullptr;
	if (((smokeModel && *smokeModel) || (smokeObject && *smokeObject)) &&
		TheGlobalData->m_initialFile.isEmpty())
	{
		std::vector<AssetSmokePart> parts;
		AsciiString model = smokeModel;
		const W3DFloorDrawModuleData* floor = nullptr;
		const W3DTreeDrawModuleData* tree = nullptr;
		if (smokeObject && *smokeObject)
		{
			const char* floorTag = std::getenv("GENERALSX_ASSET_SMOKE_FLOOR");
			if (floorTag && *floorTag)
			{
				model.clear();
				floor = findAssetSmokeFloor(smokeObject, floorTag);
				if (floor && !floor->m_startHidden && !floor->isHidden(ModelConditionFlags()))
					model = floor->m_modelName;
			}
			else
			{
				const ThingTemplate* thing = TheThingFactory ? TheThingFactory->findTemplate(smokeObject, FALSE) : nullptr;
				tree = thing ? W3DTreeDraw::getMapDrawData(*thing) : nullptr;
				if (tree)
					model = tree->m_modelName;
				else
				{
					parts = findAssetSmokeHordeParts(smokeObject);
					model = findAssetSmokeObjectModel(smokeObject);
				}
			}
			if (model.isNotEmpty())
				fprintf(stderr, "Asset smoke: object '%s' uses default model '%s'\n", smokeObject, model.str());
			else if (parts.empty())
				fprintf(stderr, "Asset smoke: no default draw model for object '%s'\n", smokeObject);
			fflush(stderr);
		}
		if (model.isNotEmpty())
			parts.insert(parts.begin(), { model, Vector3(0.0f, 0.0f, 0.0f), floor, tree });
		const Bool rendered = !parts.empty() &&
			drawAssetSmokeParts(*m_assetManager, parts, m_layerFrame.get(), getWidth(), getHeight());
		TheGameEngine->setQuitting(rendered || !INIAudit::isEnabled());
		return;
	}

	// TheSuperHackers @feature bobtista 10/07/2026 Show messages for screenshots finished by the screenshot thread.
	W3D_UpdateScreenshotMessages();

#ifdef EXTENDED_STATS
AGAIN:
#endif

#ifdef DUMP_PERF_STATS
	if( TheGlobalData->m_dumpPerformanceStatistics )
	{
		TheStatDump.dumpStats( FALSE, TRUE );
		TheWritableGlobalData->m_dumpPerformanceStatistics = FALSE;
	}
  //The <= GAME_REPLAY essentially means, GAME_SINGLE_PLAYER || GAME_LAN || GAME_SKIRMISH || GAME_REPLAY
  else if ( TheGlobalData->m_dumpStatsAtInterval && TheGameLogic->getGameMode() <= GAME_REPLAY )
  {
    Int interval = TheGlobalData->m_statsInterval;
    if ( logicFrame > 0 && (logicFrame % interval) == 0 )
    {
  	  TheStatDump.dumpStats( TRUE, TRUE );
    	TheInGameUI->message( L"-stats is running, at interval: %d.", TheGlobalData->m_statsInterval );
    }
  }
#endif

	// compute debug statistics for display later
	if (!m_hasPrepared2D)
	{
		if ( m_debugDisplayCallback == StatDebugDisplay
#if defined(RTS_DEBUG)
					|| TheGlobalData->m_benchmarkTimer > 0
#endif
				)
		{
			gatherDebugStats();
		}
#ifdef EXTENDED_STATS
		else
		{
			DX8Wrapper::stats.m_showingStats = false;
		}
#endif
	}

#ifdef SAMPLE_DYNAMIC_LIGHT
	Vector3 loc;
	loc = theDynamicLight->Get_Position();
	loc.X += theLightXOffset;
	if(loc.X>128) theLightXOffset = -theLightXOffset;
	if(loc.X<0) theLightXOffset = -theLightXOffset;
	loc.Y += theLightYOffset;
	if(loc.Y>128) theLightYOffset = -theLightYOffset;
	if(loc.Y<0) theLightYOffset = -theLightYOffset;
	theDynamicLight->Set_Position(loc);
#endif


	/// @todo Make more explicit drawing layers(ground, ground UI, objects, object UI, overlay UI)

	///@todo: Ask Vegas why the LOD optimizer hangs particle system.
 	//
  	// Predictive LOD optimizer optimizes the mesh LOD levels to match
  	// the given polygon budget
  	//
	//PredictiveLODOptimizerClass::Optimize_LODs( 5000 );

	const Bool freezeTime = m_preparedFreezeTime;

	W3DView *primaryW3DView=(W3DView *)getFirstView();

	if (!freezeTime && m_preparedTimeFast)
	{
		return;
	}

	if (!frozenCameraPass)
		Debug_Statistics::Begin_Statistics();

	if (!frozenCameraPass && TheGlobalData->m_loadScreenRender != TRUE)
	{
		//Shroud data is needed to render all other views, so handle this first.
		if (TheTerrainRenderObject)
		{
			//update the shroud surface here since it may be needed by reflections
			if (TheTerrainRenderObject->getMap())	//make sure a valid map is loaded into terrain.
			{
				if (TheTerrainRenderObject->getShroud())
				{
					TheTerrainRenderObject->getShroud()->render(primaryW3DView->getRender3DCamera());
				}
			}
		}
	}

	if (!frozenCameraPass && TheTacticalView->getTimeMultiplier() > 1)
	{
		static Int timeMultiplierCounter = 1;
		timeMultiplierCounter--;
		if (timeMultiplierCounter>1)
			return;
		timeMultiplierCounter = TheTacticalView->getTimeMultiplier();
		// limit the framerate, because while fast time is on, the game logic is running as fast as it can.
	}

	m_passDrawn = TRUE;
#ifdef SAGE_USE_SDL3
	struct LayerFrameScope
	{
		W3DLayerFrame *frame;
		UnsignedInt logicFrame;
		LayerFrameScope(W3DLayerFrame *layerFrame, UnsignedInt currentFrame) : frame(layerFrame), logicFrame(currentFrame)
		{
			if (frame)
				frame->Begin();
		}
		~LayerFrameScope()
		{
			if (!frame)
				return;
			frame->Abandon();
			if (frame->Frames_Opened() != frame->Frames_Ended())
				std::fprintf(stderr, "TEST layer-frame-span-error frame=%u opened=%llu ended=%llu\n",
					logicFrame, static_cast<unsigned long long>(frame->Frames_Opened()),
					static_cast<unsigned long long>(frame->Frames_Ended()));
		}
		LayerFrameScope(const LayerFrameScope &) = delete;
		LayerFrameScope &operator=(const LayerFrameScope &) = delete;
	} const layerFrameScope(m_layerFrame.get(), logicFrame);
	struct LayerWaterScope
	{
		WaterRenderObjClass *water;
		~LayerWaterScope()
		{
			if (water)
				water->setLayerWater(nullptr);
		}
	} const layerWaterScope{m_layerWater ? TheWaterRenderObj : nullptr};
	if (layerWaterScope.water)
	{
		m_layerWater->Begin_Frame(logicFrame);
		layerWaterScope.water->setLayerWater(m_layerWater.get());
	}
#endif
	static const bool traceRenderTime = std::getenv("GENERALSX_TEST_RENDER_TIME") != nullptr;
	using RenderClock = std::chrono::steady_clock;
	const bool timeRender = traceRenderTime;
	static const bool countSkinWork = [&]
	{
		MeshClass::Count_Skin_Work(timeRender);
		return timeRender;
	}();
	const bool logSpikes = RenderSpikeLog::enabled();
	static auto lastDrawEnd = RenderClock::now();

	{
		const auto renderStart = (timeRender || logSpikes) ? RenderClock::now() : RenderClock::time_point();
		const std::clock_t renderCpuStart = timeRender ? std::clock() : 0;

		if (DX8Wrapper::_Get_D3D_Device8() && (DX8Wrapper::_Get_D3D_Device8()->TestCooperativeLevel()) == D3D_OK)
		{
			if (TheTerrainRenderObject)
				TheTerrainRenderObject->cullTrees(primaryW3DView->getRender3DCamera());

			if (TheWaterRenderObj)
				TheWaterRenderObj->updateRenderTargetTextures(primaryW3DView->getRender3DCamera());

			if (TheW3DProjectedShadowManager)
				TheW3DProjectedShadowManager->updateRenderTargetTextures();
		}

		// Switch to offscreen RT AFTER pre-render (shadows/water) completes, BEFORE main render.
		DX8Wrapper::Pillarbox_Begin();

		Debug_Statistics::End_Statistics();	//record number of polygons rendered in RenderTargetTextures.

		//Store number of polygons rendered in renderTargetTextures.
		Int numRenderTargetPolygons=Debug_Statistics::Get_DX8_Polygons();
		Int numRenderTargetVertices=Debug_Statistics::Get_DX8_Vertices();

		// start render block
		#if defined(_ALLOW_DEBUG_CHEATS_IN_RELEASE)
    if ( (logicFrame % LOGICFRAMES_PER_SECOND == 1) || ( ! ( !m_preparedGamePaused && TheGlobalData->m_TiVOFastMode) ) )
		#else
	    if ( (logicFrame % LOGICFRAMES_PER_SECOND == 1) || ( ! (!m_preparedGamePaused && TheGlobalData->m_TiVOFastMode && m_preparedInReplayGame)) )
    #endif
		{
			//USE_PERF_TIMER(BigAssRenderLoop)
			static Bool couldRender = true;
			if ((TheGlobalData->m_breakTheMovie == FALSE) && (TheGlobalData->m_disableRender == false) && WW3D::Begin_Render( true, true, Vector3( 0.0f, 0.0f, 0.0f ), TheWaterTransparency->m_minWaterOpacity ) == WW3D_ERROR_OK)
			{

				if(TheGlobalData->m_loadScreenRender == TRUE)
				{
					if (m_hasPrepared2D)
					{
						m_interface2DCommands.Replay();
					}
					else
					{
						TheInGameUI->draw();
						if( TheMouse )
							TheMouse->draw();
					}
					WW3D::End_Render();
					return;
				}
				couldRender = true;
				// add the number of verts/polygons drawn before the main scene
				if (numRenderTargetPolygons || numRenderTargetVertices)
					Debug_Statistics::Record_DX8_Polys_And_Vertices(numRenderTargetPolygons,numRenderTargetVertices,ShaderClass::_PresetOpaqueShader);

				// GeneralsX @feature fbraz3 08/10/2026 Redirect 3D world rendering to post-processing pipeline
				if (TheGlobalData->m_retailShadowMapping &&
					TheTerrainRenderObject && TheTerrainRenderObject->getMap() && m_3DScene && m_hasPreparedShadowCameraPos)
				{
					if (!TheRetailTerrainShadow)
						TheRetailTerrainShadow = NEW RetailTerrainShadow;
					const Coord3D position = m_preparedShadowCameraPos;
					W3DLayerShadows *layerCasters = nullptr;
#ifdef SAGE_USE_SDL3
					if (m_layerFrame)
						layerCasters = m_layerFrame->Shadows();
#endif
					TheRetailTerrainShadow->render(*m_3DScene, primaryW3DView ? primaryW3DView->getRender3DCamera() : nullptr, Vector3(position.x, position.y, position.z),
						TheGlobalData->m_retailShadowMapSize > 0 ? TheGlobalData->m_retailShadowMapSize : 2048, layerCasters);
				}
				else if (TheRetailTerrainShadow)
				{
					delete TheRetailTerrainShadow;
					TheRetailTerrainShadow = nullptr;
				}
				W3DLayerPostSettings testPostFlags;
				if (W3DLayerPost::Test_Flags(testPostFlags) && TheWritableGlobalData)
				{
					TheWritableGlobalData->m_enablePostProcessing = TRUE;
					TheWritableGlobalData->m_postProcessBloom = testPostFlags.bloom;
					TheWritableGlobalData->m_postProcessHDR = testPostFlags.hdr;
					TheWritableGlobalData->m_postProcessFXAA = testPostFlags.fxaa;
				}
				if (TheW3DPostProcess)
				{
					TheW3DPostProcess->beginScene();
				}

#ifdef SAGE_USE_SDL3
				bool layerMeshScene = false;
				if (m_layerFrame)
				{
					if (TheParticleSystemManager)
					{
						m_layerFrame->Begin();
						static_cast<W3DParticleSystemManager *>(TheParticleSystemManager)->dispatchMotion();
					}
					m_layerFrame->Set_Samples(static_cast<std::uint32_t>(WW3D::Get_MSAA_Mode()));
					m_layerFrame->Set_Scene_Clear_Alpha(TheWaterTransparency ? TheWaterTransparency->m_minWaterOpacity : 0.0f);
					W3DLayerFrame::Pre_Scene_Pass prepareWater;
					if (layerWaterScope.water)
						prepareWater = [&](const W3DLayerScene &scene) {
							layerWaterScope.water->prepareLayerStandingWater(scene);
							m_layerFrame->Device().Flush_Uploads();
						};
					layerMeshScene = m_layerFrame->Begin_Mesh_Scene(getWidth(), getHeight(), logicFrame, prepareWater);
				}
				std::optional<ScopedRender2DObserver> layerOverlayCapture;
				if (layerMeshScene && m_layerInterface && m_layerFrame->Active_Scene())
				{
					m_layerInterface->Begin_Scene_Overlay(m_layerFrame->Device(), m_layerFrame->Textures(),
						m_layerFrame->Active_Scene()->formats, logicFrame);
					layerOverlayCapture.emplace(m_layerInterface);
				}
#endif
				drawViews();
#ifdef SAGE_USE_SDL3
				if (layerOverlayCapture)
				{
					layerOverlayCapture.reset();
					m_layerInterface->End_Scene_Overlay();
				}
				if (layerMeshScene)
					m_layerFrame->End_Mesh_Scene(logicFrame);
#endif

				DX8Wrapper::Draw_List_Label("post");
				if (TheW3DPostProcess)
				{
					TheW3DPostProcess->endSceneAndApply();
				}

				DX8Wrapper::Draw_List_Label("interface");
				if (TheRadar)
					TheRadar->uploadPreparedOverlay();
				std::optional<ScopedRender2DObserver> layerUiCapture;
				if (m_layerInterface)
				{
					m_layerInterface->Begin_Capture(logicFrame);
					for (const auto &source : m_preparedVideoSources)
						m_layerInterface->Record_Video_Source(source.texture, source.frame);
					layerUiCapture.emplace(m_layerInterface);
				}
				m_interface2DCommands.Replay();

#ifdef PERF_TIMERS
				TheGraphDraw->render();
				TheGraphDraw->clear();
#endif

				const char* uiTestCapture = m_preparedUiTestCapture;
				layerUiCapture.reset();
				WW3D::End_Render(false);
				Render::FrameWaitStats frameWaits;
				if (m_layerFrame)
				{
					frameWaits = m_layerFrame->Device().Take_Frame_Wait_Stats();
					m_skippedFrames.fetch_add(frameWaits.skippedFrames, std::memory_order_relaxed);
				}
				if (uiTestCapture)
					W3D_TakeCompressedScreenshot(SCREENSHOT_PNG, DEFAULT_JPEG_QUALITY, true, uiTestCapture);
				static const bool captureAssetSmoke = std::getenv("GENERALSX_ASSET_SMOKE") != nullptr;
				static bool capturedAssetSmoke = false;
				if (captureAssetSmoke && !capturedAssetSmoke)
				{
					capturedAssetSmoke = true;
					std::fprintf(stderr, "Asset smoke: completed a render pass\n");
					std::fflush(stderr);
					W3D_TakeCompressedScreenshot(SCREENSHOT_PNG, DEFAULT_JPEG_QUALITY, true);
				}
#ifdef SAGE_USE_SDL3
				if (m_layerFrame)
				{
					int targetWidth = m_preparedTargetWidth;
					int targetHeight = m_preparedTargetHeight;
					if (!getWindowed())
						SDL3_ClampFullscreenBackbuffer(static_cast<int>(getWidth()), static_cast<int>(getHeight()), targetWidth, targetHeight);
					{
						static int loggedGameW = 0;
						static int loggedGameH = 0;
						static int loggedTargetW = 0;
						static int loggedTargetH = 0;
						static int loggedWindowed = -1;
						const int gameW = static_cast<int>(getWidth());
						const int gameH = static_cast<int>(getHeight());
						const int winFlag = getWindowed() ? 1 : 0;
						if (gameW != loggedGameW || gameH != loggedGameH || targetWidth != loggedTargetW ||
							targetHeight != loggedTargetH || winFlag != loggedWindowed)
						{
							loggedGameW = gameW;
							loggedGameH = gameH;
							loggedTargetW = targetWidth;
							loggedTargetH = targetHeight;
							loggedWindowed = winFlag;
							std::fprintf(stderr, "INFO: Pillarbox: game=%dx%d, backbuffer=%dx%d, present=%dx%d, windowed=%d\n",
								gameW, gameH, targetWidth, targetHeight, targetWidth, targetHeight, winFlag);
						}
					}
					const std::string picturePath = PictureDump::Wanted(logicFrame)
						? PictureDump::Path(logicFrame) : std::string();
					m_layerFrame->Set_Samples(static_cast<std::uint32_t>(WW3D::Get_MSAA_Mode()));
					W3DLayerPostSettings postSettings;
					postSettings.bloom = TheGlobalData->isPostProcessBloom();
					postSettings.hdr = TheGlobalData->isPostProcessHDR();
					postSettings.fxaa = TheGlobalData->isPostProcessFXAA();
					if (TheW3DPostProcess)
					{
						postSettings.lookupBlend = TheW3DPostProcess->lookupBlend();
						postSettings.lookupName = TheW3DPostProcess->lookupName();
						if (postSettings.lookupBlend > 0.0f && !TheW3DPostProcess->lookupVolumePixels().empty())
							postSettings.lookupVolume = m_layerFrame->Ensure_Lookup_Volume(
								TheW3DPostProcess->lookupVolumeRevision(),
								TheW3DPostProcess->lookupVolumePixels().data(),
								static_cast<std::uint32_t>(TheW3DPostProcess->lookupVolumeSize()));
						postSettings.glow = TheW3DPostProcess->glowEnabled();
					}
					postSettings.enabled = TheGlobalData->isEnablePostProcessing() || postSettings.lookupBlend > 0.0f;
					m_layerFrame->Set_Post(postSettings, postSettings.glow ? TheW3DPostProcess->glowTextureWidth() : 0);
					m_layerFrame->Set_Old_Scene(nullptr);
					m_layerFrame->Draw(getWidth(), getHeight(), targetWidth, targetHeight, getWindowed(),
						picturePath.empty() ? nullptr : &picturePath, !TextureAudit::Hidden(), nullptr);
					if (layerWaterScope.water)
						m_layerWater->Finish_Frame();
					if (TextureAudit::Wanted(logicFrame))
					{
						m_layerFrame->Textures().Audit(logicFrame);
						m_layerFrame->Buffers().Audit(logicFrame);
					}
					if (timeRender)
					{
						const Render::FrameStats &stats = m_layerFrame->Device().Last_Frame_Stats();
						std::fprintf(stderr,
							"TEST layer-frame frame=%u cpu_ms=%.3f gpu_ms=%.3f passes=%u draws=%u transient=%llu uploaded=%llu gpu_bytes=%llu "
							"frame_span_ms=%.3f\n",
							logicFrame, stats.cpuMilliseconds, stats.gpuMilliseconds, stats.passes, stats.draws,
							static_cast<unsigned long long>(stats.transientBytes),
							static_cast<unsigned long long>(stats.uploadedBytes),
							static_cast<unsigned long long>(stats.gpuAllocatedBytes), stats.frameSpanMilliseconds);
						unsigned long long hiddenAllocated = 0;
						unsigned long long hiddenUsed = 0;
						const bool hiddenKnown = DX8Wrapper::Hidden_Device_Memory(hiddenAllocated, hiddenUsed);
						std::fprintf(stderr,
							"TEST layer-memory frame=%u dxvk_allocated=%lld dxvk_used=%lld metal_total=%llu layer_own=%llu "
							"transient_held=%llu transient_peak=%llu\n",
							logicFrame, hiddenKnown ? static_cast<long long>(hiddenAllocated) : -1LL,
							hiddenKnown ? static_cast<long long>(hiddenUsed) : -1LL,
							static_cast<unsigned long long>(stats.gpuAllocatedBytes),
							static_cast<unsigned long long>(stats.ownedBytes),
							static_cast<unsigned long long>(stats.transientHeldBytes),
							static_cast<unsigned long long>(stats.transientPeakBytes));
						const W3DLayerTextureTotals textures = m_layerFrame->Textures().Counts();
						std::fprintf(stderr,
							"TEST layer-textures frame=%u created=%llu released=%llu refused=%llu live=%llu writes=%llu uploads=%llu "
							"upload_bytes=%llu failed=%llu\n",
							logicFrame, static_cast<unsigned long long>(textures.created),
							static_cast<unsigned long long>(textures.released), static_cast<unsigned long long>(textures.refused),
							static_cast<unsigned long long>(textures.live), static_cast<unsigned long long>(textures.writes),
							static_cast<unsigned long long>(textures.uploads),
							static_cast<unsigned long long>(textures.uploadedBytes),
							static_cast<unsigned long long>(textures.failedUploads));
						const W3DLayerBufferTotals buffers = m_layerFrame->Buffers().Counts();
						std::fprintf(stderr,
							"TEST layer-twins frame=%u textures=%llu texture_bytes=%llu pending_textures=%llu eager_updated=%llu "
							"buffers=%llu buffer_bytes=%llu pending_buffers=%llu\n",
							logicFrame, static_cast<unsigned long long>(textures.live),
							static_cast<unsigned long long>(textures.liveBytes), static_cast<unsigned long long>(textures.pending),
							static_cast<unsigned long long>(textures.eagerUpdated), static_cast<unsigned long long>(buffers.live),
							static_cast<unsigned long long>(buffers.liveBytes), static_cast<unsigned long long>(buffers.waiting));
						m_layerFrame->Textures().Print_Bytes(logicFrame);
						const W3DLayerPostCounts post = m_layerFrame->Post_Counts();
						std::fprintf(stderr,
							"TEST layer-post frame=%u bloom=%d hdr=%d fxaa=%d glow=%d lookup=%.3f targets=%u target_bytes=%llu size=%dx%d glow_size=%d\n",
							logicFrame, postSettings.bloom ? 1 : 0, postSettings.hdr ? 1 : 0, postSettings.fxaa ? 1 : 0,
							postSettings.glow ? 1 : 0, postSettings.lookupBlend, post.targets, static_cast<unsigned long long>(post.bytes),
							post.width, post.height, post.glowSize);
						char offThread[256];
						DX8Wrapper::Off_Thread_Observer_Calls_By_Thread(offThread, sizeof(offThread));
						std::fprintf(stderr, "TEST layer-frame-span frame=%u opened=%llu ended=%llu off_thread_observer_calls=%llu by_thread=%s\n",
							logicFrame, static_cast<unsigned long long>(m_layerFrame->Frames_Opened()),
							static_cast<unsigned long long>(m_layerFrame->Frames_Ended()), DX8Wrapper::Off_Thread_Observer_Calls(), offThread);
						m_layerFrame->Buffers().Print_Counts(logicFrame);
						if (logicFrame == 80)
							m_layerFrame->Textures().Print_Largest(logicFrame, 50);
					}
				}
#endif
				if (logSpikes)
				{
					const auto drawEnd = RenderClock::now();
					RenderSpikeLog::endFrame(logicFrame,
						std::chrono::duration<double, std::milli>(drawEnd - renderStart).count(),
						std::chrono::duration<double, std::milli>(drawEnd - lastDrawEnd).count());
					lastDrawEnd = drawEnd;
				}
				if (timeRender)
				{
					const auto microseconds = std::chrono::duration_cast<std::chrono::microseconds>(
						RenderClock::now() - renderStart).count();
					const auto cpuMicroseconds = static_cast<long long>(
						(std::clock() - renderCpuStart) * (1000000.0 / CLOCKS_PER_SEC));
					const SortingBufferStats::Frame sorting = SortingBufferStats::take();
					const DX8SkinFVFCategoryContainer::SkinSplit skinSplit = DX8SkinFVFCategoryContainer::Take_Split();
					std::fprintf(stderr,
						"TEST render-time frame=%u us=%lld cpu_us=%lld main_wait_ms=%.3f in_flight_ms=%.3f acquire_ms=%.3f skipped=%u quiesce_count=%u cull_ms=%.3f skin_render_ms=%.3f sort_ib_peak=%u sort_vb_peak=%u sort_foreign=%u skin_fill_ms=%.3f skin_draw_ms=%.3f skin_draws=%u skin_us_per_draw=%.2f dx8_draws=%u\n",
						logicFrame, static_cast<long long>(microseconds), cpuMicroseconds,
						m_mainWaitMicroseconds.exchange(0, std::memory_order_relaxed) / 1000.0, frameWaits.inFlightMs,
						frameWaits.acquireMs, frameWaits.skippedFrames, m_quiesceCount.exchange(0, std::memory_order_relaxed),
						RTS3DScene::Take_Cull_Milliseconds(), DX8SkinFVFCategoryContainer::Take_Render_Milliseconds(), sorting.indexPeak, sorting.vertexPeak, sorting.foreignThread, skinSplit.fillMs, skinSplit.drawMs, skinSplit.draws,
						skinSplit.draws ? skinSplit.drawMs * 1000.0 / skinSplit.draws : 0.0, DX8Wrapper::Take_Draw_Calls());
					if (countSkinWork)
					{
						const MeshSkinWork skin = MeshClass::Take_Skin_Work();
						std::fprintf(stderr, "TEST layer-skin frame=%u calls=%llu vertices=%llu deforms=%llu us=%llu\n",
							logicFrame, skin.calls, skin.vertices, skin.deforms, skin.microseconds);
					}
				}
				if (uiTestCapture)
					UiTest::markCaptured(logicFrame);
			}
			else
			{
				if (couldRender)
				{
					couldRender = false;
					DEBUG_LOG(("Could not do WW3D::Begin_Render()!  Are we ALT-Tabbed out?"));
				}
			}
		}
	}

#ifdef EXTENDED_STATS
	if (DX8Wrapper::stats.m_disableOverhead) {
		goto AGAIN;
	}
#endif
}

#define LETTER_BOX_FADE_TIME	1000.0f		///1000 ms.

/** Render letter-box border at top/bottom of display
*/
void W3DDisplay::renderLetterBox(UnsignedInt currentTime)
{
		if (m_letterBoxEnabled)
		{	if (m_letterBoxFadeLevel != 1.0f)
			{
				m_letterBoxFadeLevel = (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel > 1.0f)
					m_letterBoxFadeLevel = 1.0f;
			}

			UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
			Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
			TheTacticalView->setOrigin(0, height);
#else
			drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
			drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
		}
		else
		{
			//letter box is disabled, but may still be fading out
			if (m_letterBoxFadeLevel != 0.0f)
			{
				m_letterBoxFadeLevel = 1.0f - (currentTime - m_letterBoxFadeStartTime)/LETTER_BOX_FADE_TIME;
				if (m_letterBoxFadeLevel < 0.0f)
					m_letterBoxFadeLevel = 0.0f;

				UnsignedInt lbcolor = (Int)(m_letterBoxFadeLevel * 255.0f) << 24;

#ifdef SLIDE_LETTERBOX
				Int height = (Int)(getHeight() * 0.12f * m_letterBoxFadeLevel);
				TheTacticalView->setOrigin(0, height);
#else
				drawFillRect( 0, 0, m_width, (m_height-(9.0f/16.0f * m_width))*0.5f, lbcolor );
				//drawFillRect( 0, m_height-(m_height-(9.0f/16.0f * m_width))*0.5f, m_width, m_height, lbcolor );
#endif
			}
			else
			{
				//box has finished fading out
#ifdef SLIDE_LETTERBOX
				TheTacticalView->setOrigin(0, 0);
#else
				m_letterBoxEnabled = FALSE;
#endif
			}
		}
}

Bool W3DDisplay::isLetterBoxFading()
{
	if (m_letterBoxEnabled && m_letterBoxFadeLevel != 1.0f)
		return TRUE;
	if (!m_letterBoxEnabled && m_letterBoxFadeLevel != 0.0f)
		return TRUE;
	return FALSE;
}

//WST 10/2/2002 added query function.  JSC Integrated 5/20/03
Bool W3DDisplay::isLetterBoxed()
{
	return (m_letterBoxEnabled);
}

// W3DDisplay::createLightPulse ===============================================
/** Create a "light pulse" which is a dynamic light that grows, decays
	* and vanishes over several frames */
//=============================================================================
void W3DDisplay::createLightPulse( const Coord3D *pos, const RGBColor *color,
																	 Real innerRadius, Real attenuationWidth,
																	 UnsignedInt increaseFrameTime,
																	 UnsignedInt decayFrameTime//, Bool donut
																	 )
{
	if (m_3DScene == nullptr)
		return;
	if (innerRadius+attenuationWidth<2.0*PATHFIND_CELL_SIZE_F + 1.0f) {
		return; // it basically won't make any visual difference.  jba.
	}
	W3DDynamicLight * theDynamicLight = m_3DScene->getADynamicLight();
	// turn it on.
	theDynamicLight->setEnabled(true);

	theDynamicLight->Set_Ambient( Vector3( color->red, color->green, color->blue ) );
	theDynamicLight->Set_Diffuse( Vector3( color->red, color->green, color->blue) );
	theDynamicLight->Set_Position(Vector3(pos->x, pos->y, pos->z));
	theDynamicLight->Set_Far_Attenuation_Range(innerRadius, innerRadius + attenuationWidth);
	theDynamicLight->setFrameFade(increaseFrameTime, decayFrameTime);
	theDynamicLight->setDecayRange();
	theDynamicLight->setDecayColor();
	//theDynamicLight->setDonut(donut);
	// (gth) CNC3 enable far attenuation.  C&C3 defaults to disabled.  Must enable to match Generals. MW 8-06-03
	theDynamicLight->Set_Flag(LightClass::FAR_ATTENUATION,true);
}

void W3DDisplay::toggleLetterBox()
{
	m_letterBoxEnabled = !m_letterBoxEnabled;
	m_letterBoxFadeStartTime = timeGetTime();

	//WST  9/18/2002 This is not a script api to prevent cheat. JSC Integrated 5/20/03
	if( TheTacticalView )
	{
		TheTacticalView->setZoomLimited( !m_letterBoxEnabled );
	}
}

void W3DDisplay::enableLetterBox(Bool enable)
{
	if (enable)
	{
		if (!m_letterBoxEnabled)
		{
			//letterbox mode not previously enabled
			m_letterBoxEnabled = TRUE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002 - This is not a script api to prevent cheat.  JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 0 );
			}
		}
	}
	else
	{
		if (m_letterBoxEnabled)
		{
			//letterbox mode no previously disabled
			m_letterBoxEnabled = FALSE;
			m_letterBoxFadeStartTime = timeGetTime();

			//WST  9/18/2002. JSC Integrated 5/20/03
			if( TheTacticalView )
			{
				TheTacticalView->setZoomLimited( 1 );
			}
		}
	}
}

// W3DDisplay::setTimeOfDay ===================================================
/** */
//=============================================================================
void W3DDisplay::refreshWorldLightColors(TimeOfDay tod)
{
	if (m_3DScene)
	{
		const RGBColor ambient = TheGlobalData->m_terrainObjectsLighting[tod][0].ambient * m_worldLightScale;
		m_3DScene->Set_Ambient_Light(Vector3(ambient.red, ambient.green, ambient.blue));
	}
	for (Int i = 0; i < LightEnvironmentClass::MAX_LIGHTS; ++i)
	{
		if (!m_myLight[i])
			continue;
		const RGBColor diffuse = TheGlobalData->m_terrainObjectsLighting[tod][i].diffuse * m_worldLightScale;
		m_myLight[i]->Set_Diffuse(Vector3(diffuse.red, diffuse.green, diffuse.blue));
	}
}

void W3DDisplay::setTimeOfDay( TimeOfDay tod )
{
	refreshWorldLightColors(tod);
	for (Int i=0; i<LightEnvironmentClass::MAX_LIGHTS; i++)
	{
		if( m_myLight[i] )
		{
			const auto *ol = &TheGlobalData->m_terrainObjectsLighting[tod][i];

			m_myLight[i]->Set_Ambient( Vector3( 0.0f, 0.0f, 0.0f ) );
			m_myLight[i]->Set_Specular( Vector3(0,0,0) );
			Matrix3D mtx;
			mtx.Set(Vector3(1,0,0), Vector3(0,1,0), Vector3(ol->lightPos.x, ol->lightPos.y, ol->lightPos.z), Vector3(0,0,0));
			m_myLight[i]->Set_Transform(mtx);
		}
	}
	if(TheTerrainRenderObject) {
		TheTerrainRenderObject->setTimeOfDay(tod);
		TheTacticalView->forceRedraw();
	}
}

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::setCircularClip(Int x, Int y, Int radius)
{
	m_circleClipX = x;
	m_circleClipY = y;
	m_circleClipRadius = radius;
}

Bool W3DDisplay::clipLineToCircle(Int &x0, Int &y0, Int &x1, Int &y1, Real width) const
{
	if (!m_circleClipRadius)
		return TRUE;

	const Real radius = m_circleClipRadius - width * 0.5f - 0.75f;
	const Real x = x0 - m_circleClipX;
	const Real y = y0 - m_circleClipY;
	const Real dx = x1 - x0;
	const Real dy = y1 - y0;
	const Real lengthSq = dx * dx + dy * dy;
	if (lengthSq == 0 || radius <= 0)
		return FALSE;

	const Real along = x * dx + y * dy;
	const Real discriminant = along * along + lengthSq * (radius * radius - x * x - y * y);
	if (discriminant <= 0)
		return FALSE;
	const Real reach = WWMath::Sqrt(discriminant);
	const Real start = MAX(0.0f, (-along - reach) / lengthSq);
	const Real end = MIN(1.0f, (-along + reach) / lengthSq);
	if (start >= end)
		return FALSE;

	x1 = std::lround(x0 + dx * end);
	y1 = std::lround(y0 + dy * end);
	x0 = std::lround(x0 + dx * start);
	y0 = std::lround(y0 + dy * start);
	return x0 != x1 || y0 != y1;
}

void W3DDisplay::drawLine( Int startX, Int startY,
													 Int endX, Int endY,
													 Real lineWidth,
													 UnsignedInt lineColor )
{
	if (!clipLineToCircle(startX, startY, endX, endY, lineWidth))
		return;
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor );

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}

void W3DDisplay::drawTexturedLine(const Image *image, ICoord2D start, ICoord2D end, Real width)
{
	if (!clipLineToCircle(start.x, start.y, end.x, end.y, width))
		return;
	TextureClass *texture = WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);
	if (!texture)
		return;
	setup2DRenderState(texture, DRAW_IMAGE_ALPHA, FALSE);
	const Region2D &uv = *image->getUV();
	m_2DRender->Add_Line(Vector2(start.x, start.y), Vector2(end.x, end.y),
		width, RectClass(uv.lo.x, uv.lo.y, uv.hi.x, uv.hi.y));
	if (!m_isBatching)
		m_2DRender->Render();
	texture->Release_Ref();
}

// W3DDisplay::drawLine =======================================================
/** draw a line on the display in pixel coordinates with the specified color */
//=============================================================================
void W3DDisplay::drawLine( Int startX, Int startY,
													 Int endX, Int endY,
													 Real lineWidth,
													 UnsignedInt lineColor1,UnsignedInt lineColor2 )
{
	if (!clipLineToCircle(startX, startY, endX, endY, lineWidth))
		return;
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Line( Vector2( startX, startY ), Vector2( endX, endY ),
												lineWidth, lineColor1, lineColor2 );

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}

}


// W3DDisplay::drawOpenRect ===================================================
//=============================================================================
void W3DDisplay::drawOpenRect( Int startX, Int startY, Int width, Int height,
															 Real lineWidth, UnsignedInt lineColor )
{
	if (m_circleClipRadius)
	{
		const Int endX = startX + width;
		const Int endY = startY + height;
		drawLine(startX, startY, endX, startY, lineWidth, lineColor);
		drawLine(endX, startY, endX, endY, lineWidth, lineColor);
		drawLine(endX, endY, startX, endY, lineWidth, lineColor);
		drawLine(startX, endY, startX, startY, lineWidth, lineColor);
		return;
	}

	if (m_isClippedEnabled)
	{
		ICoord2D start, end, returnStart, returnEnd;
		start.x = startX;
		start.y = startY;

		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX + width;
		start.y = startY;
		end.x = start.x;
		end.y = start.y + height;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);

		start.x = startX;
		start.y = startY + height;
		end.x = start.x + width;
		end.y = start.y;
		if(ClipLine2D(&start, &end, &returnStart, &returnEnd, &m_clipRegion ))
			drawLine( returnStart.x, returnStart.y, returnEnd.x, returnEnd.y, lineWidth, lineColor);
	}
	else
	{
		setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

		m_2DRender->Add_Outline( RectClass( startX, startY,
																				startX + width, startY + height ),
														 lineWidth, lineColor );

		if (!m_isBatching)
		{
			m_2DRender->Render();
		}
	}

}

// W3DDisplay::drawFillRect ===================================================
//=============================================================================
void W3DDisplay::drawFillRect( Int startX, Int startY, Int width, Int height,
															 UnsignedInt color )
{
	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

	const RectClass rect(startX, startY, startX + width, startY + height);
	if (m_circleClipRadius)
		drawCircularClipQuad(rect, RectClass(0, 0, 1, 1), color, FALSE);
	else
		m_2DRender->Add_Rect(rect, 0, 0, color);

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}

void W3DDisplay::drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color)
{
	// sanity
	if(percent < 1 || percent > 100)
		return;

	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

// The rectangles are numberd as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//
	// we're done, lets just draw one rectangle for it all.
	if(percent == 100)
	{
		m_2DRender->Add_Rect(RectClass( startX, startY,
																		startX + width, startY + height), 0,0, color);
	}
	else if( percent> 75)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height), 0,0, color);
		// rectangle #3
		m_2DRender->Add_Rect(RectClass( startX, startY + height/2,
																		startX + width/2, startY + height), 0,0, color);
		// draw the part of rectangle 4
		Real remain = percent - 75;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX, startY),
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + (width/2 * percentDraw), startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX, startY + height/2 - (height/2 * percentDraw)),
													Vector2(startX, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}

	}
	else if( percent > 50)
	{
		//rectangle #1 & 2
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height), 0,0, color);
		// draw the part of rectangle 3
		Real remain = percent - 50;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX, startY + height - (height/2 * percentDraw)),
													Vector2(startX, startY + height),
													Vector2(startX + width/2, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 - ( width/2 * percentDraw), startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else if(percent > 25)
	{
		// rectangle #1
		m_2DRender->Add_Rect(RectClass( startX + width/2, startY,
																		startX + width, startY + height/2), 0,0, color);
		// draw the part of rectangle 2
		Real remain = percent - 25;
		if(remain > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + height),
													Vector2(startX + width, startY + height/2),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(remain - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width - (width/2 * percentDraw), startY + height),
													Vector2(startX + width, startY + height),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(remain)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width, startY + height/2),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + height/2 + ( height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}
	else
	{
				// draw the part of rectangle 1

		if(percent > 12)
		{
			//draw the full triangle
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);

			// draw the part of triangle
			Real percentDraw = (Real)(percent - 12)/ 13;
			m_2DRender->Add_Tri(Vector2(startX + width, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width, startY + (height/2 * percentDraw)),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
		else
		{
			// draw the part of triangle
			Real percentDraw = (Real)(percent)/ 12;
			m_2DRender->Add_Tri(Vector2(startX + width/2, startY),
													Vector2(startX + width/2, startY + height/2),
													Vector2(startX + width/2 + (width/2 * percentDraw), startY ),
													Vector2(0,0),Vector2(0,0),Vector2(0,0),color);
		}
	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}


//--------------------------------------------------------------------------------------------------------------------
// W3DDisplay::drawRemainingRectClock
// Variation added by Kris -- October 2002
// This version will overlay a clock progress from the specified percentage to 100%. Essentially, this function will
// "reveal" an icon as it progresses towards completion.
//--------------------------------------------------------------------------------------------------------------------
void W3DDisplay::drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color, const Image *image)
{
	if (m_circleClipRadius > 0)
	{
		if (percent < 0 || percent >= 100)
			return;
		TextureClass *tex = nullptr;
		RectClass uvRect(0.0f, 0.0f, 1.0f, 1.0f);
		if (image)
		{
			tex = WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);
			if (tex)
			{
				tex->Init();
				if (tex->Is_Missing_Texture())
				{
					tex->Release_Ref();
					tex = nullptr;
				}
				else
				{
					const Region2D *uv = image->getUV();
					uvRect.Set(uv->lo.x, uv->lo.y, uv->hi.x, uv->hi.y);
				}
			}
		}
		setup2DRenderState(tex, DRAW_IMAGE_ALPHA, FALSE);
		const Int segments = 100;
		const Real step = 6.283185307f / segments;
		const Vector2 center(m_circleClipX, m_circleClipY);
		const Vector2 uvCenter((uvRect.Left + uvRect.Right) * 0.5f, (uvRect.Top + uvRect.Bottom) * 0.5f);
		const Real uvHalfW = (uvRect.Right - uvRect.Left) * 0.5f;
		const Real uvHalfH = (uvRect.Bottom - uvRect.Top) * 0.5f;
		for (Int i = percent; i < segments; ++i)
		{
			const Real first = i * step;
			const Real last = (i + 1) * step;
			const Real sinA = WWMath::Sin(first);
			const Real cosA = WWMath::Cos(first);
			const Real sinB = WWMath::Sin(last);
			const Real cosB = WWMath::Cos(last);
			const Vector2 a(center.X + m_circleClipRadius * sinA, center.Y - m_circleClipRadius * cosA);
			const Vector2 b(center.X + m_circleClipRadius * sinB, center.Y - m_circleClipRadius * cosB);
			const Vector2 uvA = tex ? Vector2(uvCenter.X + uvHalfW * sinA, uvCenter.Y - uvHalfH * cosA) : Vector2(0.0f, 0.0f);
			const Vector2 uvB = tex ? Vector2(uvCenter.X + uvHalfW * sinB, uvCenter.Y - uvHalfH * cosB) : Vector2(0.0f, 0.0f);
			const Vector2 uvC = tex ? uvCenter : Vector2(0.0f, 0.0f);
			m_2DRender->Add_Tri(center, b, a, uvC, uvB, uvA, color);
		}
		if (!m_isBatching)
			m_2DRender->Render();
		if (tex)
			tex->Release_Ref();
		return;
	}

	// sanity
	if( percent < 0 || percent > 99 )
		return;

	setup2DRenderState(nullptr, DRAW_IMAGE_ALPHA, FALSE);

// The rectangles are numbered as follows
//(x,y)	|---------|
//			| 4  | 1  |
//			|----+----|
//			| 3  | 2  |
//			|---------| (x + width, y + width)
//

	Int midX = startX + width/2;
	Int midY = startY + height/2;
	Int endX = startX + width;
	Int endY = startY + height;
	Int halfWidth = width/2;
	Int halfHeight = height/2;

	if( percent == 0 )
	{
		// We just started, so draw the entire remaining rectangle.
		// #1, #2, #3, and #4
		m_2DRender->Add_Rect( RectClass( startX, startY, endX, endY ), 0, 0, color );
	}
	else if( percent < 25 )
	{
		//1-25%
		//-----

		//Rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );

		//Rectangle #2
		m_2DRender->Add_Rect( RectClass( midX, midY, endX, endY ), 0, 0, color );

		//Handle rectangle #1 than needs partial rendering.
		if( percent < 13 )
		{
			//1-12%
  		//-----

			//Draw the 2nd half of rectangle #1
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #1
			Real percentDraw = (Real)( 13 - percent ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, startY ), Vector2( endX - halfWidth * percentDraw, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//13-24%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 13 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, midY ), Vector2( endX, startY + halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 50 )
	{
		//25-49%
		//------

		//rectangle #3 & 4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, endY ), 0, 0, color );

		//Handle rectangle #2 that needs partial rendering.
		if( percent < 38 )
		{
			//25-37%
  		//-----

			//Draw the 2nd half of rectangle #2
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #2
			Real percentDraw = (Real)( percent - 25 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( endX, endY ), Vector2( endX, midY + halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//38-49%
			//------

			//Draw the last part of the 2nd half of rectangle #1
			Real percentDraw = (Real)( percent - 38 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, endY ), Vector2( endX - halfWidth * percentDraw, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else if( percent < 75 )
	{
		//50-74%
		//------

		//Rectangle #4
		m_2DRender->Add_Rect( RectClass( startX, startY, midX, midY ), 0, 0, color );

		//Handle rectangle #3 that needs partial rendering.
		if( percent < 63 )
		{
			//50-62%
  		//-----

			//Draw the 2nd half of rectangle #3
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #3
			Real percentDraw = (Real)( percent - 50 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, endY ), Vector2( midX - halfWidth * percentDraw, endY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//62-74%
			//------

			//Draw the last part of the 2nd half of rectangle #3
			Real percentDraw = (Real)( percent - 62 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, midY ), Vector2( startX, endY - halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}
	else
	{
		//75-99%
		//------

		//Handle rectangle #4 that needs partial rendering.
		if( percent < 87 )
		{
			//75-87%
  		//-----

			//Draw the 2nd half of rectangle #4
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );

			//Draw the last part of the 1st portion of rectangle #4
			Real percentDraw = (Real)( percent - 75 ) / 13;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( startX, startY ), Vector2( startX, midY - halfHeight * percentDraw ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
		else
		{
			//88-99%
			//------

			//Draw the last part of the 2nd half of rectangle #4
			Real percentDraw = (Real)( percent - 88 ) / 12;
			m_2DRender->Add_Tri( Vector2( midX, midY ), Vector2( midX, startY ), Vector2( startX + halfWidth * percentDraw, startY ),
													 Vector2( 0, 0 ), Vector2( 0, 0 ), Vector2( 0, 0 ), color );
		}
	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
	}
}


// W3DDisplay::drawImage ======================================================
/** Draws an images at the screen coordinates and keeps it within the end
	* screen coords specified */
//=============================================================================
void W3DDisplay::drawImage( const Image *image, Int startX, Int startY,
														Int endX, Int endY, Color color, DrawImageMode mode)
{

	// sanity
	if( image == nullptr )
		return;

	const Region2D *uv = image->getUV();
	drawImageUV(image, startX, startY, endX, endY, RectClass(uv->lo.x, uv->lo.y, uv->hi.x, uv->hi.y), color, mode);
}

void W3DDisplay::drawImagePart( const Image *image, Int startX, Int startY, Int endX, Int endY,
	const Region2D &part, Color color, DrawImageMode mode )
{
	if( image == nullptr )
		return;

	const Region2D *uv = image->getUV();
	const Real width = uv->hi.x - uv->lo.x;
	const Real height = uv->hi.y - uv->lo.y;
	RectClass uvRect;
	if( BitIsSet( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
	{
		uvRect.Top = uv->lo.y + part.lo.x * height;
		uvRect.Bottom = uv->lo.y + part.hi.x * height;
		uvRect.Right = uv->hi.x - part.lo.y * width;
		uvRect.Left = uv->hi.x - part.hi.y * width;
	}
	else
	{
		uvRect.Left = uv->lo.x + part.lo.x * width;
		uvRect.Right = uv->lo.x + part.hi.x * width;
		uvRect.Top = uv->lo.y + part.lo.y * height;
		uvRect.Bottom = uv->lo.y + part.hi.y * height;
	}
	drawImageUV(image, startX, startY, endX, endY, uvRect, color, mode);
}

Bool W3DDisplay::hasImageTexture(const Image *image)
{
	if (!image)
		return FALSE;
	if (BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
		return image->getRawTextureData() != nullptr;

	TextureClass *texture = WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);
	if (!texture)
		return FALSE;
	texture->Init();
	const Bool available = texture->Is_Initialized() && !texture->Is_Missing_Texture();
	texture->Release_Ref();
	return available;
}

Bool W3DDisplay::readTextureAlpha(const AsciiString& name, std::vector<UnsignedByte>& alpha, Int& width, Int& height)
{
	AsciiString filename = name;
	if (!strchr(filename.str(), '.'))
		filename.concat(".tga");
	auto path = makeBfmeAssetPath("Art/CompiledTextures/", filename.str());
	if (path.empty())
		return FALSE;
	path.replace(path.rfind('.') + 1, std::string::npos, "dds");
	FileInfo info;
	constexpr unsigned maxExtent = 512;
	constexpr unsigned headerSize = 4 + sizeof(LegacyDDSURFACEDESC2);
	if (!TheFileSystem->getFileInfo(path.c_str(), &info) ||
		info.size() <= headerSize || info.size() > 2 * maxExtent * maxExtent)
		return FALSE;

	DDSFileClass dds(path.c_str(), 0);
	if (!dds.Is_Available() || dds.Get_Type() != DDS_TEXTURE)
		return FALSE;
	const WW3DFormat format = dds.Get_Format();
	if (format != WW3D_FORMAT_DXT1 && format != WW3D_FORMAT_DXT3 && format != WW3D_FORMAT_DXT5)
		return FALSE;
	const unsigned w = dds.Get_Width(0);
	const unsigned h = dds.Get_Height(0);
	if (!w || !h || w > maxExtent || h > maxExtent ||
		dds.Get_Level_Size(0) > info.size() - headerSize || !dds.Load())
		return FALSE;

	const unsigned stride = (w + 3) & ~3u;
	std::vector<UnsignedInt> pixels(stride * ((h + 3) & ~3u));
	dds.Copy_Level_To_Surface(0, WW3D_FORMAT_A8R8G8B8, w, h,
		reinterpret_cast<UnsignedByte*>(pixels.data()), stride * sizeof(pixels.front()));
	alpha.resize(w * h);
	width = w;
	height = h;
	for (unsigned y = 0; y < h; ++y)
		for (unsigned x = 0; x < w; ++x)
			alpha[y * w + x] = pixels[y * stride + x] >> 24;
	return TRUE;
}

void W3DDisplay::drawCircularClipQuad(const RectClass &rect, const RectClass &uv, Color color, Bool rotated)
{
	if (rect.Width() <= 0 || rect.Height() <= 0)
		return;

	const Int first = MAX(static_cast<Int>(rect.Top), m_circleClipY - m_circleClipRadius);
	const Int last = MIN(static_cast<Int>(rect.Bottom), m_circleClipY + m_circleClipRadius);
	for (Int y = first; y < last; ++y)
	{
		const Real dy = y + 0.5f - m_circleClipY;
		const Real reach = WWMath::Sqrt(m_circleClipRadius * m_circleClipRadius - dy * dy);
		const Real left = MAX(rect.Left, m_circleClipX - reach);
		const Real right = MIN(rect.Right, m_circleClipX + reach);
		if (left >= right)
			continue;

		const Real fLeft = (left - rect.Left) / rect.Width();
		const Real fRight = (right - rect.Left) / rect.Width();
		const Real fTop = (y - rect.Top) / rect.Height();
		const Real fBottom = (y + 1 - rect.Top) / rect.Height();
		m_2DRender->Flush_If_Needed(6);
		if (rotated)
		{
			const Real uTop = uv.Right - uv.Width() * fTop;
			const Real uBottom = uv.Right - uv.Width() * fBottom;
			const Real vLeft = uv.Top + uv.Height() * fLeft;
			const Real vRight = uv.Top + uv.Height() * fRight;
			m_2DRender->Add_Tri(Vector2(left, y), Vector2(left, y + 1), Vector2(right, y),
				Vector2(uTop, vLeft), Vector2(uBottom, vLeft), Vector2(uTop, vRight), color);
			m_2DRender->Add_Tri(Vector2(right, y + 1), Vector2(right, y), Vector2(left, y + 1),
				Vector2(uBottom, vRight), Vector2(uTop, vRight), Vector2(uBottom, vLeft), color);
		}
		else
		{
			m_2DRender->Add_Quad(RectClass(left, y, right, y + 1),
				RectClass(uv.Left + uv.Width() * fLeft, uv.Top + uv.Height() * fTop,
					uv.Left + uv.Width() * fRight, uv.Top + uv.Height() * fBottom), color);
		}
	}
}

void W3DDisplay::drawImageUV( const Image *image, Int startX, Int startY, Int endX, Int endY,
	const RectClass &uvRect, Color color, DrawImageMode mode )
{
	if (m_isClippedEnabled)
	{
		if (endX <= m_clipRegion.lo.x ||
			endY <= m_clipRegion.lo.y ||
			startX >= m_clipRegion.hi.x ||
			startY >= m_clipRegion.hi.y)
		{
			return;	//nothing to render
		}
	}

	// !!
	// Remember to update the GUIEditDisplay::drawImage when you make
	// changes to this, it technically uses W3D code to render itself,
	// but it not derived on the W3DDisplay
	// !!

	TextureClass *tex = nullptr;
	if (BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
		tex = (TextureClass *)(image->getRawTextureData());
	else
		tex = WW3DAssetManager::Get_Instance()->Get_Texture(image->getFilename().str(), MIP_LEVELS_1);

	Bool grayscale = (mode == DRAW_IMAGE_GRAYSCALE);
	setup2DRenderState(tex, mode, grayscale);

	RectClass screen_rect(startX,startY,endX,endY);
	RectClass uv_rect = uvRect;

	if (m_isClippedEnabled)
	{
		//need to clip this quad to clip rectangle
		if (screen_rect.Left < m_clipRegion.lo.x || screen_rect.Right > m_clipRegion.hi.x || screen_rect.Top < m_clipRegion.lo.y || screen_rect.Bottom > m_clipRegion.hi.y)
		{
			RectClass clipped_rect;
			RectClass clipped_uv_rect;

			if( BitIsSet( image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE ) )
			{


				//
				//	Clip the polygons to the specified area
				//

				// GeneralsX @bugfix BenderAI 13/02/2026 Use MAX/MIN macros (cross-platform, defined in BaseTypeCore.h)
				clipped_rect.Left		= MAX (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= MIN (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= MAX (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= MIN (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//

				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Right	= uv_rect.Right - (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Left		= uv_rect.Right - (uv_rect.Width () * percent);
			}
			else

			{

				//
				//	Clip the polygons to the specified area
				//

				// GeneralsX @bugfix BenderAI 13/02/2026 Use MAX/MIN macros (cross-platform, defined in BaseTypeCore.h)
				clipped_rect.Left		= MAX (screen_rect.Left, m_clipRegion.lo.x);
				clipped_rect.Right	= MIN (screen_rect.Right, m_clipRegion.hi.x);
				clipped_rect.Top		= MAX (screen_rect.Top, m_clipRegion.lo.y);
				clipped_rect.Bottom	= MIN (screen_rect.Bottom, m_clipRegion.hi.y);

				//
				//	Clip the texture to the specified area
				//

				float percent				= ((clipped_rect.Left - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Left		= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Right - screen_rect.Left) / screen_rect.Width ());
				clipped_uv_rect.Right	= uv_rect.Left + (uv_rect.Width () * percent);

				percent						= ((clipped_rect.Top - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Top		= uv_rect.Top + (uv_rect.Height () * percent);

				percent						= ((clipped_rect.Bottom - screen_rect.Top) / screen_rect.Height ());
				clipped_uv_rect.Bottom	= uv_rect.Top + (uv_rect.Height () * percent);
			}

			//
			//	Use the clipped rectangles to render
			//
			screen_rect = clipped_rect;
			uv_rect		= clipped_uv_rect;
		}
	}

	if (m_circleClipRadius)
	{
		drawCircularClipQuad(screen_rect, uv_rect, color, BitIsSet(image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE));
	}
	else if (BitIsSet(image->getStatus(), IMAGE_STATUS_ROTATED_90_CLOCKWISE))
	{

		m_2DRender->Add_Tri( Vector2( screen_rect.Left, screen_rect.Top ),
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( uv_rect.Right, uv_rect.Top),
												 Vector2( uv_rect.Left, uv_rect.Top),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 color );

		m_2DRender->Add_Tri( Vector2( screen_rect.Right, screen_rect.Bottom ),
												 Vector2( screen_rect.Right, screen_rect.Top ),
												 Vector2( screen_rect.Left, screen_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Bottom ),
												 Vector2( uv_rect.Right, uv_rect.Bottom ),
												 Vector2( uv_rect.Left, uv_rect.Top ),
												 color );

	}
	else
	{

		// just draw as normal
		m_2DRender->Add_Quad( screen_rect, uv_rect, color );

	}

	if (!m_isBatching)
	{
		m_2DRender->Render();
		m_2DRender->Enable_Grayscale(false);
		if (mode == DRAW_IMAGE_ADDITIVE || mode == DRAW_IMAGE_SOLID || mode == DRAW_IMAGE_MULTIPLY)
		{
			m_2DRender->Enable_Alpha(true);
		}
	}

	if (tex != nullptr && !BitIsSet(image->getStatus(), IMAGE_STATUS_RAW_TEXTURE))
	{
		tex->Release_Ref();
	}

}

//============================================================================
// W3DDisplay::createVideoBuffer
//============================================================================

VideoBuffer*	W3DDisplay::createVideoBuffer()
{
	const DX8Caps* caps = DX8Wrapper::Get_Current_Caps();
	if (!caps)
		return nullptr;
#ifdef RTS_HAS_FFMPEG
	if (caps->Support_Texture_Format(WW3D_FORMAT_A8R8G8B8))
		return NEW W3DVideoBuffer(VideoBuffer::TYPE_A8R8G8B8, m_layerInterface != nullptr);
#endif
	VideoBuffer::Type format = VideoBuffer::TYPE_UNKNOWN;

	/// @todo query video player for supported formats - we assume bink formats here

	// first try to use the native format

	WW3DFormat displayFormat = DX8Wrapper::getBackBufferFormat();

	if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( displayFormat ))
	{
		format = W3DVideoBuffer::W3DFormatToType( displayFormat );
	}

	if ( format == VideoBuffer::TYPE_UNKNOWN )
	{
		if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_X8R8G8B8 ))
		{
			format = VideoBuffer::TYPE_X8R8G8B8;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_R8G8B8 ))
		{
			format = VideoBuffer::TYPE_R8G8B8;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_R5G6B5 ))
		{
			format = VideoBuffer::TYPE_R5G6B5;
		}
		else if ( DX8Wrapper::Get_Current_Caps()->Support_Texture_Format( WW3D_FORMAT_X1R5G5B5 ))
		{
			format = VideoBuffer::TYPE_X1R5G5B5;
		}
		else
		{
			// card does not support any of the formats we need
			return nullptr;
		}
	}
	// on low mem machines, render every video in 16bit
	if (TheGameLODManager && (!TheGameLODManager->didMemPass() || W3DShaderManager::getChipset() == DC_GEFORCE2))
		format = VideoBuffer::TYPE_R5G6B5;

	W3DVideoBuffer *buffer = NEW W3DVideoBuffer(format, m_layerInterface != nullptr);

	return buffer;
}

//============================================================================
// W3DDisplay::drawScaledVideoBuffer
//============================================================================

void W3DDisplay::drawScaledVideoBuffer( VideoBuffer *buffer, VideoStreamInterface *stream )
{
	// TheSuperHackers @bugfix Mauller 20/07/2025 scale videos based on screen size so they are shown in their original aspect
	Real videoAspect = (Real)stream->width() / (Real)stream->height();
	Real displayAspect = (Real)getWidth() / (Real)getHeight();
	Bool wideAspect = displayAspect >= videoAspect;

	Int startX = 0;
	Int endX = 0;
	Int startY = 0;
	Int endY = 0;

	if (wideAspect)
	{
		// TheSuperHackers @info if we are in a wide aspect, we scale the videos width and fill the height
		Real heightScale = (Real)getHeight() / (Real)stream->height();
		startX = (getWidth() / 2.0f) - (stream->width() * heightScale / 2.0f);
		endX = (getWidth() / 2.0f) + (stream->width() * heightScale / 2.0f);

		endY = getHeight();
	}
	else
	{
		// TheSuperHackers @info if we are in a narrow aspect, we scale the videos height and fill the width
		Real widthScale = (Real)getWidth() / (Real)stream->width();
		startY = (getHeight() / 2.0f) - (stream->height() * widthScale / 2.0f);
		endY = (getHeight() / 2.0f) + (stream->height() * widthScale / 2.0f);

		endX = getWidth();
	}

	drawVideoBuffer( buffer, startX, startY, endX, endY );
}

//============================================================================
// W3DDisplay::drawVideoBuffer
//============================================================================

void W3DDisplay::drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY, Int endX, Int endY )
{
	W3DVideoBuffer *vbuffer = (W3DVideoBuffer*) buffer;
	if (vbuffer->Layer_Frame())
		m_videoFramesRecorded.fetch_add(1, std::memory_order_relaxed);
	if (m_recordingVideoSources)
	{
		TextureClass *tex = vbuffer->texture();
		if (tex)
			tex->Add_Ref();
		m_preparedVideoSources.push_back({tex, vbuffer->Layer_Frame()});
	}
	else if (m_layerInterface)
	{
		m_layerInterface->Record_Video_Source(vbuffer->texture(), vbuffer->Layer_Frame());
	}

	setup2DRenderState(vbuffer->texture(), DRAW_IMAGE_ALPHA, FALSE);

	m_2DRender->Add_Quad( RectClass( startX, startY, endX, endY ),
												vbuffer->Rect( 0, 0, 1, 1) );
	
	if (!m_isBatching)
	{
		m_2DRender->Render();
	}

}

// W3DDisplay::setClipRegion ============================================
/** Set the clipping region for images.
  @todo: Make this work for all primitives, not just drawImage. */
//=============================================================================
void W3DDisplay::setClipRegion( IRegion2D *region )
{
		// assign new region
		m_clipRegion = *region;
		m_isClippedEnabled = TRUE;

}

//=============================================================================
/* we don't really need to override this call, since we will soon be called to
	update every shroud cell explicitly...
*/
void W3DDisplay::clearShroud()
{
	// nothing
}

//=============================================================================
void W3DDisplay::setBorderShroudLevel(UnsignedByte level)
{
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		TheTerrainRenderObject->getShroud()->setBorderShroudLevel((W3DShroudLevel)level);
	}
}

//=============================================================================
void W3DDisplay::setShroudLevel( Int x, Int y, CellShroudStatus setting )
{
	if (TheTerrainRenderObject && TheTerrainRenderObject->getShroud())
	{
		#ifdef INTENSE_DEBUG
		TheTerrainRenderObject->getShroud()->setShroudFilter(false);
		#endif
		if( setting == CELLSHROUD_SHROUDED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_shroudAlpha );
		else if( setting == CELLSHROUD_FOGGED )
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_fogAlpha );///< @todo placeholder to get feedback on logic work while graphic side being decided
		else
			TheTerrainRenderObject->getShroud()->setShroudLevel(x, y, (W3DShroudLevel)TheGlobalData->m_clearAlpha );
		//Logic is saying shroud.  We can add alpha levels here in client if needed.
		// W3DShroud is a 0-255 alpha byte.  Logic shroud is a double reference count.

		TheTerrainRenderObject->notifyShroudChanged();

	}
}


/** Start/Stop capturing an AVI movie*/
void W3DDisplay::toggleMovieCapture()
{
	WW3D::Toggle_Movie_Capture("Movie",30);
}

void W3DDisplay::takeScreenShot(ScreenshotFormat format, Int jpegQuality)
{
	W3D_TakeCompressedScreenshot(format, jpegQuality);
}


#if defined(RTS_DEBUG)

static FILE *AssetDumpFile=nullptr;

void dumpMeshAssets(MeshClass *mesh)
{
	if (mesh)
	{
		TextureClass *texture;
		//MaterialInfoClass	*material = mesh->Get_Material_Info();
		MeshModelClass *model=mesh->Get_Model();
		for (int stage=0;stage<MeshMatDescClass::MAX_TEX_STAGES;++stage)
		{
			for (int pass=0;pass<model->Get_Pass_Count();++pass)
			{
				if (model->Has_Texture_Array(pass,stage))
				{
					for (int i=0;i<model->Get_Polygon_Count();++i)
					{
						if ((texture=model->Peek_Texture(i,pass,stage)) != nullptr)
						{
							fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
						}
					}
				}
				else
				{
					if ((texture=model->Peek_Single_Texture(pass,stage)) != nullptr)
					{
						fprintf(AssetDumpFile,"\t%s\n",texture->Get_Texture_Name().str());
					}
				}
			}
		}
	}
}

void dumpHLODAssets(HLodClass *hlod)
{
	if (hlod)
	{
		//model composed of multiple meshes.
		for (Int i=0; i<hlod->Get_Num_Sub_Objects(); i++)
		{
			RenderObjClass *subObj=hlod->Get_Sub_Object(i);
			if (subObj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				dumpHLODAssets((HLodClass *)subObj);
			else
			if (subObj->Class_ID() == RenderObjClass::CLASSID_MESH)
				dumpMeshAssets((MeshClass *)subObj);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/**  dump all used models/textures to a file.*/
//-------------------------------------------------------------------------------------------------
void W3DDisplay::dumpModelAssets(const char *path)
{
	if (m_3DScene)
	{
		AssetDumpFile=fopen(path,"w");
		if (AssetDumpFile)
		{
			fprintf(AssetDumpFile,"Models and Textures used on %s:\n\n",TheGlobalData->m_mapName.str());
			SceneIterator *sceneIter = m_3DScene->Create_Iterator();
			sceneIter->First();
			while(!sceneIter->Is_Done())
			{
				RenderObjClass * robj = sceneIter->Current_Item();
				if (robj->Class_ID() == RenderObjClass::CLASSID_HLOD)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpHLODAssets((HLodClass *)robj);
				}
				else
				if (robj->Class_ID() == RenderObjClass::CLASSID_MESH)
				{	fprintf(AssetDumpFile,"%s.W3D:\n",robj->Get_Name());
					dumpMeshAssets((MeshClass *)robj);
				}
				sceneIter->Next();
			}
			m_3DScene->Destroy_Iterator(sceneIter);
			fclose(AssetDumpFile);
		}
	}
}
#endif	//only include above code in debug and internal
//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the model referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadModelAssets( AsciiString model )
{

	if( m_assetManager )
	{
		AsciiString nameWithExtension;

		nameWithExtension.format( "%s.w3d", model.str() );
		m_assetManager->Load_3D_Assets( nameWithExtension.str() );

	}

}

static bool Preload_Gpu_Off()
{
	static const bool off = []
	{
		const char* value = std::getenv( "GENERALSX_PRELOAD_GPU_OFF" );
		return value && *value && *value != '0';
	}();
	return off;
}

void W3DDisplay::preloadTemplateAssets( const std::vector<const ThingTemplate*>& templates )
{
	if( m_assetManager == nullptr )
		return;

	m_assetManager->Clear_Missing_Render_Objects();
	RenderThreadQuiesceScope quiesce( this );
	const W3DLayerBuffers::PreloadTotals gpuBefore = m_layerFrame ? m_layerFrame->Buffers().Preload_Totals() : W3DLayerBuffers::PreloadTotals();
	const std::chrono::steady_clock::time_point started = std::chrono::steady_clock::now();
	const std::clock_t cpuStarted = std::clock();
	std::unordered_set<std::string> seen;
	for( std::vector<const ThingTemplate*>::const_iterator it = templates.begin(); it != templates.end(); ++it )
	{
		const ThingTemplate* thingTemplate = *it;
		const std::chrono::steady_clock::time_point templateStarted = std::chrono::steady_clock::now();
		const ModuleInfo& drawInfo = thingTemplate->getDrawModuleInfo();
		for( Int i = 0; i < drawInfo.getCount(); ++i )
		{
			const ModuleData* data = drawInfo.getNthData( i );
			if( data )
				data->preloadClientAssets( thingTemplate->getAssetScale(), seen );
		}
		if( RenderSpikeLog::enabled() )
		{
			const double templateMs = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - templateStarted ).count();
			if( templateMs >= 500.0 )
				std::fprintf( stderr, "PRELOAD slow template=%s ms=%.1f\n", thingTemplate->getName().str(), templateMs );
		}
	}
	if( RenderSpikeLog::enabled() )
	{
		const double ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - started ).count();
		std::fprintf( stderr, "PRELOAD templates=%zu assets=%zu ms=%.1f cpu_ms=%.1f\n", templates.size(), seen.size(), ms, 1000.0 * static_cast<double>( std::clock() - cpuStarted ) / CLOCKS_PER_SEC );
	}
	if( m_layerFrame )
	{
		m_layerFrame->Device().Flush_Uploads();
		const W3DLayerBuffers::PreloadTotals gpuAfter = m_layerFrame->Buffers().Preload_Totals();
		const double ms = std::chrono::duration<double, std::milli>( std::chrono::steady_clock::now() - started ).count();
		std::fprintf( stderr, "PRELOAD gpu meshes=%llu textures=%llu buffers=%llu shaders=0 ms=%.1f cpu_ms=%.1f\n",
			static_cast<unsigned long long>( gpuAfter.meshes - gpuBefore.meshes ), static_cast<unsigned long long>( gpuAfter.textures - gpuBefore.textures ),
			static_cast<unsigned long long>( gpuAfter.buffers - gpuBefore.buffers ), ms, 1000.0 * static_cast<double>( std::clock() - cpuStarted ) / CLOCKS_PER_SEC );
	}
}

void W3DDisplay::preloadRenderObjectGpu( RenderObjClass& robj )
{
	if( Preload_Gpu_Off() || !m_layerFrame )
		return;
	m_layerFrame->Buffers().Prewarm_Render_Object( robj );
}

//-------------------------------------------------------------------------------------------------
/** Preload using the W3D asset manager the texture referenced by the string parameter */
//-------------------------------------------------------------------------------------------------
void W3DDisplay::preloadTextureAssets( AsciiString texture )
{

	if( m_assetManager )
	{
		TextureClass *theTexture = m_assetManager->Get_Texture( texture.str() );
		if( theTexture )
		{
			if( !theTexture->Is_Initialized() )
				theTexture->Init();
			if( m_layerFrame && !Preload_Gpu_Off() )
				m_layerFrame->Buffers().Prewarm_Texture( *theTexture );
			theTexture->Release_Ref();
		}
	}

}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
void W3DDisplay::doSmartAssetPurgeAndPreload(const char* usageFileName)
{
	if (!m_assetManager || !usageFileName || !*usageFileName)
		return;

	DynamicVectorClass<StringClass> names(8000);

	// use TheFileSystem here so we can bigify these files
	File* f = TheFileSystem->openFile(usageFileName, File::READ | File::TEXT);
	if (f)
	{
		for (;;)
		{
			AsciiString tmp;
			if (f->scanString(tmp) == FALSE)
				break;

			// allow for comments in the file. Note that this doesn't allow for comments
			// with spaces! doh. oh well. better than nothing.
			if (tmp.str()[0] == ';')
				continue;

			names.Add(StringClass(tmp.str()));
		}
		f->close();
	}

	// just free everything if there's no exclusion list file (send in an empty list)
	m_assetManager->Free_Assets_With_Exclusion_List(names);
}

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
#if defined(RTS_DEBUG)
void W3DDisplay::dumpAssetUsage(const char* mapname)
{
	if (!m_assetManager || !mapname || !*mapname)
		return;

	DynamicVectorClass<StringClass> names(8000);
	m_assetManager->Create_Asset_List(names);

	const char* leafname = strrchr(mapname, '\\');
	if (leafname)
		++leafname;					// point to first character after the last backslash
	else
		leafname = mapname;		// point to the start of the filename

	char buf[256];
	int idx = 1;
	while (true)
	{
		snprintf(buf, ARRAY_SIZE(buf), "AssetUsage_%s_%04d.txt", leafname, idx);
		if (_access(buf, 0) != 0)
			break;	// it exists, we're good
		++idx;
	}

	FILE *fp = fopen(buf, "w");
	if (fp)
	{
		for (int i=0; i<names.Count(); i++)
		{
			const char* n = names[i];
			fprintf(fp, "%s\n", n);
		}
		fclose(fp);
	}
}
#endif

//-------------------------------------------------------------------------------------------------
static void drawFramerateBar()
{
	static DWORD prevTime = timeGetTime();
	DWORD now = timeGetTime();
	Real percTime = (1000.0f / (now - prevTime) ) / (1000.0f / TheGlobalData->m_framesPerSecondLimit);

	if (percTime > 1.0f)
		percTime = 1.0f;
	else if (percTime < 0.0f)
		percTime = 0.0f;
	Int width = REAL_TO_INT(percTime * TheDisplay->getWidth());
	UnsignedInt colorToUse = GameMakeColor( REAL_TO_UNSIGNEDBYTE((1.0f - percTime) * 255),
																					REAL_TO_UNSIGNEDBYTE(percTime * 255),
																					0,
																					0x7F);

	TheDisplay->drawFillRect(1, 1, width, 15, colorToUse);
	prevTime = now;
}

void W3DDisplay::drawImageTriangles(const char *texture, const Coord2D *points, const Coord2D *uv, Int count, Color color)
{
	if (!m_2DRender || count < 3)
		return;

	TextureClass *tex = nullptr;
	Real uScale = 1.0f;
	Real vScale = 1.0f;
	if (texture)
	{
		tex = WW3DAssetManager::Get_Instance()->Get_Texture(texture, MIP_LEVELS_1);
		if (!tex)
			return;

		tex->Init();
		if (tex->Is_Missing_Texture() || tex->Get_Width() == 0 || tex->Get_Height() == 0)
		{
			tex->Release_Ref();
			return;
		}
		uScale /= tex->Get_Original_Width();
		vScale /= tex->Get_Original_Height();
	}

	setup2DRenderState(tex, DRAW_IMAGE_ALPHA, FALSE);
	struct Vertex
	{
		Coord2D point;
		Coord2D uv;
	};
	const auto submit = [&](Vertex a, Vertex b, Vertex c)
	{
		const Real cross = (b.point.x - a.point.x) * (c.point.y - a.point.y) -
			(b.point.y - a.point.y) * (c.point.x - a.point.x);
		if (cross > 0)
			std::swap(b, c);
		m_2DRender->Flush_If_Needed(3);
		m_2DRender->Add_Tri(Vector2(a.point.x, a.point.y), Vector2(b.point.x, b.point.y),
			Vector2(c.point.x, c.point.y), Vector2(a.uv.x * uScale, a.uv.y * vScale),
			Vector2(b.uv.x * uScale, b.uv.y * vScale), Vector2(c.uv.x * uScale, c.uv.y * vScale), color);
	};
	static const auto normals = []
	{
		std::array<Coord2D, 48> result;
		for (size_t i = 0; i < result.size(); ++i)
		{
			const Real angle = WWMATH_TWO_PI * i / result.size();
			result[i] = {std::cos(angle), std::sin(angle)};
		}
		return result;
	}();
	const Real apothem = m_circleClipRadius * std::cos(WWMATH_PI / normals.size());
	const auto inside = [&](Coord2D point)
	{
		const Real x = point.x - m_circleClipX;
		const Real y = point.y - m_circleClipY;
		return x * x + y * y <= apothem * apothem;
	};
	std::vector<Vertex> polygon, clipped;
	for (Int i = 0; i + 2 < count; i += 3)
	{
		if (m_circleClipRadius <= 0 || (inside(points[i]) && inside(points[i + 1]) && inside(points[i + 2])))
		{
			submit({points[i], uv[i]}, {points[i + 1], uv[i + 1]}, {points[i + 2], uv[i + 2]});
			continue;
		}
		polygon.assign({{points[i], uv[i]}, {points[i + 1], uv[i + 1]}, {points[i + 2], uv[i + 2]}});
		for (Coord2D normal : normals)
		{
			if (polygon.empty())
				break;
			const auto distance = [&](Coord2D point)
			{
				return apothem - normal.x * (point.x - m_circleClipX) - normal.y * (point.y - m_circleClipY);
			};
			clipped.clear();
			Vertex previous = polygon.back();
			Real previousDistance = distance(previous.point);
			for (Vertex next : polygon)
			{
				const Real nextDistance = distance(next.point);
				if ((previousDistance < 0) != (nextDistance < 0))
				{
					const Real t = previousDistance / (previousDistance - nextDistance);
					clipped.push_back({
						{previous.point.x + (next.point.x - previous.point.x) * t,
						 previous.point.y + (next.point.y - previous.point.y) * t},
						{previous.uv.x + (next.uv.x - previous.uv.x) * t,
						 previous.uv.y + (next.uv.y - previous.uv.y) * t}});
				}
				if (nextDistance >= 0)
					clipped.push_back(next);
				previous = next;
				previousDistance = nextDistance;
			}
			polygon.swap(clipped);
		}
		for (size_t at = 2; at < polygon.size(); ++at)
			submit(polygon.front(), polygon[at - 1], polygon[at]);
	}
	if (!m_isBatching)
		m_2DRender->Render();
	if (tex)
		tex->Release_Ref();
}
