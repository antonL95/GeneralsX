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

// FILE: W3DDisplay.h /////////////////////////////////////////////////////////
//
// W3D Implementation for the W3D Display which is responsible for creating
// and maintaining the entire visual display
//
// Author: Colin Day, April 2001
//
///////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Lib/RGBColor.h"
#include "Lib/Coord3D.h"

#include "GameClient/Display.h"
#include "WW3D2/lightenvironment.h"
#include "WW3D2/render2d.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

class VideoBuffer;
struct W3DVideoFrameData;
class W3DDebugDisplay;
class W3DRenderThread;
class DisplayString;
class W3DAssetManager;
class LightClass;
class Render2DClass;
class RTS3DScene;
class RTS2DScene;
class RTS3DInterfaceScene;
class TextureClass;
class RectClass;
class W3DLayerFrame;
class W3DLayerInterface;
namespace RetailFX { class LiveWater; }


//=============================================================================
/** W3D implementation of the game display which is responsible for creating
  * all interaction with the screen and updating the display
	*/
class W3DDisplay : public Display
{

public:
	W3DDisplay();
	virtual ~W3DDisplay() override;
	static Bool useVolumeShadows();

	virtual void init() override;  ///< initialize or re-initialize the system
 	virtual void reset() override;																///< Reset system

	virtual void setWidth( UnsignedInt width ) override;
	virtual void setHeight( UnsignedInt height ) override;
	virtual Bool getViewportRect( Int& x, Int& y, Int& width, Int& height ) const override;
	virtual Bool setDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed ) override;
	virtual Bool setRenderSize( UnsignedInt xres, UnsignedInt yres ) override;
	virtual Bool resizeWindow( UnsignedInt pixelWidth, UnsignedInt pixelHeight ) override;
	virtual Int getDisplayModeCount() override;	///<return number of display modes/resolutions supported by video card.
	virtual void getDisplayModeDescription(Int modeIndex, Int *xres, Int *yres, Int *bitDepth) override;	///<return description of mode
 	virtual void setGamma(Real gamma, Real bright, Real contrast, Bool calibrate) override;
	virtual void doSmartAssetPurgeAndPreload(const char* usageFileName) override;
#if defined(RTS_DEBUG)
	virtual void dumpAssetUsage(const char* mapname) override;
#endif

	//---------------------------------------------------------------------------
	// Drawing management
	virtual void setClipRegion( IRegion2D *region ) override;	///< Set clip rectangle for 2D draw operations.
	virtual Bool	isClippingEnabled() override { return m_isClippedEnabled; }
	virtual void	enableClipping( Bool onoff ) override { m_isClippedEnabled = onoff; }

	virtual void update() override; ///< Update the client state of the display
	virtual void step() override; ///< Do one fixed time step
	void prepareDraw() override;
	void prepare2D() override;
	void finishDraw() override;
	void waitForDraw() override;
	Bool isFrameInFlight() const override { return m_frameInFlight; }
	void quiesceRenderThread() override;
	void resumeRenderThread() override;
	Bool isRenderThreadQuiesced() const { return m_renderQuiesceDepth > 0; }
	void processWindowResize() override;
	Bool prepareFrozenCameraPass() override;
	virtual void draw() override;
	void drawFrame();

	/// @todo Replace these light management routines with a LightManager singleton
	virtual void createLightPulse( const Coord3D *pos, const RGBColor *color, Real innerRadius,Real outerRadius,
																 UnsignedInt increaseFrameTime, UnsignedInt decayFrameTime//, Bool donut = FALSE
																 ) override;
	virtual void setTimeOfDay ( TimeOfDay tod ) override;

	/// draw a line on the display in screen coordinates
	virtual void drawLine( Int startX, Int startY, Int endX, Int endY,
												 Real lineWidth, UnsignedInt lineColor ) override;

	/// draw a line on the display in screen coordinates
	virtual void drawLine( Int startX, Int startY, Int endX, Int endY,
												 Real lineWidth, UnsignedInt lineColor1, UnsignedInt lineColor2 ) override;

	void drawTexturedLine(const Image *image, ICoord2D start, ICoord2D end, Real width) override;

	/// draw a rect border on the display in pixel coordinates with the specified color
	virtual void drawOpenRect( Int startX, Int startY, Int width, Int height,
														 Real lineWidth, UnsignedInt lineColor ) override;

	/// draw a filled rect on the display in pixel coords with the specified color
	virtual void drawFillRect( Int startX, Int startY, Int width, Int height,
														 UnsignedInt color ) override;

	/// Draw a percentage of a rectangle, much like a clock (0 to x%)
	virtual void drawRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color) override;

	/// Draw's the remaining percentage of a rectangle (x% to 100)
	virtual void drawRemainingRectClock(Int startX, Int startY, Int width, Int height, Int percent, UnsignedInt color, const Image *image = nullptr) override;

	/// draw an image fit within the screen coordinates
	virtual void drawImage( const Image *image, Int startX, Int startY,
													Int endX, Int endY, Color color = 0xFFFFFFFF, DrawImageMode mode=DRAW_IMAGE_ALPHA) override;
	void drawImageTriangles(const char *texture, const Coord2D *points, const Coord2D *uv, Int count, Color color) override;
	virtual void drawImagePart( const Image *image, Int startX, Int startY, Int endX, Int endY,
		const Region2D &part, Color color = 0xFFFFFFFF, DrawImageMode mode = DRAW_IMAGE_ALPHA ) override;
	Bool hasImageTexture(const Image *image) override;
	Bool readTextureAlpha(const AsciiString& name, std::vector<UnsignedByte>& alpha, Int& width, Int& height) override;
	void setCircularClip(Int x, Int y, Int radius) override;

	/// draw a video buffer fit within the screen coordinates
	virtual void drawScaledVideoBuffer( VideoBuffer *buffer, VideoStreamInterface *stream ) override;
	UnsignedInt videoFramesRecorded() const override { return m_videoFramesRecorded.load(std::memory_order_relaxed); }
	virtual void drawVideoBuffer( VideoBuffer *buffer, Int startX, Int startY,
													Int endX, Int endY ) override;

	virtual VideoBuffer*	createVideoBuffer() override;							///< Create a video buffer that can be used for this display

	virtual void takeScreenShot(ScreenshotFormat format, Int jpegQuality) override;	//save screenshot in specified format
	virtual void toggleMovieCapture() override;			//enable AVI or frame capture mode.

	virtual void toggleLetterBox() override;	///<enabled letter-boxed display
	virtual void enableLetterBox(Bool enable) override;	///<forces letter-boxed display on/off

	virtual Bool isLetterBoxFading() override;	///<returns true while letterbox fades in/out
	virtual Bool isLetterBoxed() override;

	virtual void clearShroud() override;
	virtual void setShroudLevel(Int x, Int y, CellShroudStatus setting) override;
	virtual void setBorderShroudLevel(UnsignedByte level) override;	///<color that will appear in unused border terrain.
#if defined(RTS_DEBUG)
	virtual void dumpModelAssets(const char *path) override;	///< dump all used models/textures to a file.
#endif
	virtual void preloadModelAssets( AsciiString model ) override;			///< preload model asset
	virtual void preloadTextureAssets( AsciiString texture ) override;	///< preload texture asset
	virtual void preloadTemplateAssets( const std::vector<const ThingTemplate*>& templates ) override;
	void preloadRenderObjectGpu( RenderObjClass& robj );

	/// @todo Need a scene abstraction
	static RTS3DScene *m_3DScene;							///< our 3d scene representation
	static RTS2DScene *m_2DScene;							///< our 2d scene representation
	static RTS3DInterfaceScene *m_3DInterfaceScene;	///< our 3d interface scene that draws last (for 3d mouse cursor, etc)
	static W3DAssetManager *m_assetManager;		///< W3D asset manager

	void drawFPSStats();								///< draw the fps on the screen
	void applyTestRenderSize();
	virtual Real getAverageFPS() override;						///< return the average FPS.
	virtual Real getCurrentFPS() override;						///< return the current FPS.
	virtual Int getDisplayRefreshRate() const override;
	virtual Int getLastFrameDrawCalls() override;				///< returns the number of draw calls issued in the previous frame

protected:
	void Load_Pipeline_List();
	void Save_Pipeline_List();

	Bool applyDisplayMode( UnsignedInt xres, UnsignedInt yres, UnsignedInt bitdepth, Bool windowed, Bool sizeWindow );
	void initAssets();									///< init assets for WW3D
	void init3DScene();									///< init 3D scene for WW3D
	void init2DScene();									///< init 2D scene for WW3D
	void gatherDebugStats();						///< compute debug stats
	void drawDebugStats();							///< display debug stats
	void drawCurrentDebugDisplay();			///< draws current debug display
	void calculateTerrainLOD();						///< Calculate terrain LOD.
	void renderLetterBox(UnsignedInt time);							///< draw letter box border
	void updateLevelOfDetail();
	void updateAverageFPS();	///< calculate the average fps over the last 30 frames.
	void setup2DRenderState(TextureClass *tex, DrawImageMode mode, Bool grayscale);
	void drawImageUV( const Image *image, Int startX, Int startY, Int endX, Int endY,
		const RectClass &uvRect, Color color, DrawImageMode mode );
	virtual void onBeginBatch() override;
	virtual void onEndBatch() override;
	virtual void onFlush() override;

	Byte m_initialized;												///< TRUE when system is initialized
	std::unique_ptr<W3DLayerFrame> m_layerFrame;
	W3DLayerInterface *m_layerInterface = nullptr;
	bool m_layerCursorHidden = false;
	std::unique_ptr<RetailFX::LiveWater> m_layerWater;
	LightClass *m_myLight[LightEnvironmentClass::MAX_LIGHTS];										///< light hack for now
	RGBColor m_worldLightScale = {1.0f, 1.0f, 1.0f};
	Coord3D m_preparedShadowCameraPos = {0.0f, 0.0f, 0.0f};
	Bool m_hasPreparedShadowCameraPos = FALSE;
	UnsignedInt m_preparedLogicFrame = 0;
	const char *m_preparedUiTestCapture = nullptr;
	Bool m_hasPreparedLogicFrame = FALSE;
	Bool m_preparedGamePaused = FALSE;
	Bool m_preparedInReplayGame = FALSE;
	Bool m_passDrawn = FALSE;
	Bool m_frozenCameraPass = FALSE;
	Bool m_preparedFreezeTime = FALSE;
	Bool m_preparedTimeFast = FALSE;
	Int m_preparedTargetWidth = 0;
	Int m_preparedTargetHeight = 0;
	void runMinimizeTest();
	void traceAssetLoads();
	Int m_resizedWindowWidth = 0;
	Int m_resizedWindowHeight = 0;
	std::atomic<std::int64_t> m_mainWaitMicroseconds{0};
	std::atomic<std::uint32_t> m_skippedFrames{0};
	std::atomic<UnsignedInt> m_videoFramesRecorded{0};
	std::atomic<std::uint32_t> m_quiesceCount{0};
	UnsignedInt m_minimizeRestoreFrame = 0;
	std::uint32_t m_minimizeSkippedBase = 0;
	double m_minimizeMainWaitMaxMs = 0.0;
	struct PreparedVideoSource
	{
		TextureClass *texture;
		std::shared_ptr<const W3DVideoFrameData> frame;
	};
	Render2DCommandList m_interface2DCommands;
	std::vector<PreparedVideoSource> m_preparedVideoSources;
	Bool m_hasPrepared2D = FALSE;
	Bool m_recordingVideoSources = FALSE;
	UnsignedInt m_preparedLetterBoxNow = 0;
	Int m_renderQuiesceDepth = 0;
	Bool m_frameInFlight = FALSE;
	void clearPrepared2D();
	void refreshWorldLightColors(TimeOfDay tod);
	Render2DClass *m_2DRender;								///< interface for common 2D functions
	IRegion2D m_clipRegion;									///< the clipping region for images
	Bool m_isClippedEnabled;	///<used by 2D drawing operations to define clip re
	Int m_circleClipX = 0;
	Int m_circleClipY = 0;
	Int m_circleClipRadius = 0;
	Bool clipLineToCircle(Int &x0, Int &y0, Int &x1, Int &y1, Real width) const;
	void drawCircularClipQuad(const RectClass &rect, const RectClass &uv, Color color, Bool rotated);
	Real m_averageFPS;		///<average fps over the last 30 frames.
	Real m_currentFPS;		///<current fps value.

	TextureClass *m_batchTexture;
	DrawImageMode m_batchMode;
	Bool m_batchGrayscale;
	Bool m_batchNeedsInit;

#if defined(RTS_DEBUG)
	Int64 m_timerAtCumuFPSStart;
#endif

	enum
	{
		FPS,							///< debug display frames per second
		Frame,						///< debug display current frame
		Polygons,					///< debug display polygons
		Vertices,					///< debug display vertices
		VideoRam,					///< debug display for video ram used
		DebugInfo,				///< miscellaneous debug info string
		KEY_MOUSE_STATES, ///< keyboard modifier and mouse button states.
		MousePosition,    ///< debug display mouse position
		Particles,        ///< debug display particles
		TerrainParticles, ///< debug display for terrain-conforming particles
		Objects,          ///< debug display total number of objects
		NetIncoming,			///< debug display network incoming stats
		NetOutgoing,			///< debug display network outgoing stats
		NetStats,					///< debug display network performance stats.
		NetFPSAverages,		///< debug display all players' average fps.
		SelectedInfo,			///< debug display for the selected object in the UI
		TerrainStats,			///< debug display for the terrain renderer

		DisplayStringCount
	};

	DisplayString *m_displayStrings[DisplayStringCount];
	DisplayString *m_benchmarkDisplayString;
	DisplayString *m_cinematicDisplayString = nullptr;

	W3DDebugDisplay *m_nativeDebugDisplay;
	std::unique_ptr<W3DRenderThread> m_renderThread;

};
