# GeneralsX @build BenderAI 13/02/2026 Disable Miles/Bink for Linux (Windows-only)
set(GAMEENGINEDEVICE_SRC
#    Include/MilesAudioDevice/MilesAudioManager.h
#    Include/VideoDevice/Bink/BinkVideoPlayer.h (see GeneralsMD/Code/GameEngineDevice/Include/W3DDevice/GameClient/W3DGameClient.h createVideoPlayer)
#    Include/W3DDevice/Common/W3DConvert.h
    Include/W3DDevice/Common/W3DFunctionLexicon.h
#    Include/W3DDevice/Common/W3DModuleFactory.h
    Include/W3DDevice/Common/W3DRadar.h
    Include/W3DDevice/Common/W3DThingFactory.h
    Include/W3DDevice/GameClient/BaseHeightMap.h
    Include/W3DDevice/GameClient/W3DRetailPostEffect.h
    Include/W3DDevice/GameClient/W3DRetailGpuParticles.h
#    Include/W3DDevice/GameClient/camerashakesystem.h
    Include/W3DDevice/GameClient/FlatHeightMap.h
    Include/W3DDevice/GameClient/HeightMap.h
    Include/W3DDevice/GameClient/Module/W3DDebrisDraw.h
    Include/W3DDevice/GameClient/Module/W3DDefaultDraw.h
    Include/W3DDevice/GameClient/Module/W3DBuffDraw.h
    Include/W3DDevice/GameClient/Module/W3DLaserDraw.h
    Include/W3DDevice/GameClient/Module/W3DModelDraw.h
    Include/W3DDevice/GameClient/Module/W3DScriptedModelDraw.h
    Include/W3DDevice/GameClient/Module/W3DHordeModelDraw.h
    Include/W3DDevice/GameClient/Module/W3DProjectileStreamDraw.h
    Include/W3DDevice/GameClient/Module/W3DPropDraw.h
    Include/W3DDevice/GameClient/Module/W3DFloorDraw.h
    Include/W3DDevice/GameClient/Module/W3DQuadrupedDraw.h
    Include/W3DDevice/GameClient/Module/W3DSailModelDraw.h
    Include/W3DDevice/GameClient/Module/W3DStreakDraw.h
    Include/W3DDevice/GameClient/Module/W3DLightDraw.h
    Include/W3DDevice/GameClient/Module/W3DTornadoDraw.h
    Include/W3DDevice/GameClient/Module/W3DRopeDraw.h
    Include/W3DDevice/GameClient/Module/W3DSupplyDraw.h
    Include/W3DDevice/GameClient/Module/W3DTankDraw.h
    Include/W3DDevice/GameClient/Module/W3DTreeDraw.h
    Include/W3DDevice/GameClient/Module/W3DTruckDraw.h
    Include/W3DDevice/GameClient/TerrainTex.h
    Include/W3DDevice/GameClient/TileData.h
#    Include/W3DDevice/GameClient/W3DAssetManager.h
#    Include/W3DDevice/GameClient/W3DAssetManagerExposed.h
#    Include/W3DDevice/GameClient/W3DBibBuffer.h
#    Include/W3DDevice/GameClient/W3DBridgeBuffer.h
#    Include/W3DDevice/GameClient/W3DBufferManager.h
#    Include/W3DDevice/GameClient/W3DCustomScene.h
    Include/W3DDevice/GameClient/W3DDebugDisplay.h
    Include/W3DDevice/GameClient/W3DDebugIcons.h
    Include/W3DDevice/GameClient/W3DDisplay.h
    Include/W3DDevice/GameClient/W3DDisplayString.h
    Include/W3DDevice/GameClient/W3DDisplayStringManager.h
#    Include/W3DDevice/GameClient/W3DDynamicLight.h
#    Include/W3DDevice/GameClient/W3DFileSystem.h
    Include/W3DDevice/GameClient/W3DGadget.h
#    Include/W3DDevice/GameClient/W3DGameClient.h
    Include/W3DDevice/GameClient/W3DGameFont.h
    Include/W3DDevice/GameClient/W3DGameWindow.h
    Include/W3DDevice/GameClient/W3DGameWindowManager.h
    Include/W3DDevice/GameClient/W3DGUICallbacks.h
#    Include/W3DDevice/GameClient/W3DInGameUI.h
#    Include/W3DDevice/GameClient/W3DMirror.h
    Include/W3DDevice/GameClient/W3DMouse.h
    Include/W3DDevice/GameClient/W3DParticleSys.h
    Include/W3DDevice/GameClient/W3DPostProcess.h
    Include/W3DDevice/GameClient/W3DPostProcessShaders.h
    Include/W3DDevice/GameClient/RetailShadowLayerSpec.h
    Include/W3DDevice/GameClient/RetailTerrainShadow.h
    Include/W3DDevice/GameClient/RetailEffectCapture.h
    Include/W3DDevice/GameClient/RetailShaderDump.h
    Include/W3DDevice/GameClient/RetailEffectDraw.h
    Include/W3DDevice/GameClient/RetailEffectInput.h
#    Include/W3DDevice/GameClient/W3DPoly.h
    Include/W3DDevice/GameClient/W3DProfilerFrameCapture.h
#    Include/W3DDevice/GameClient/W3DProjectedShadow.h
    Include/W3DDevice/GameClient/W3DPropBuffer.h
    Include/W3DDevice/GameClient/W3DScorch.h
#    Include/W3DDevice/GameClient/W3DRoadBuffer.h
#    Include/W3DDevice/GameClient/W3DScene.h
    Include/W3DDevice/GameClient/W3DShaderManager.h
#    Include/W3DDevice/GameClient/W3DShadow.h
#    Include/W3DDevice/GameClient/W3DShroud.h
    Include/W3DDevice/GameClient/W3DSmudge.h
    Include/W3DDevice/GameClient/W3DSnow.h
#    Include/W3DDevice/GameClient/W3DStatusCircle.h
    Include/W3DDevice/GameClient/W3DTerrainBackground.h
    Include/W3DDevice/GameClient/W3DBillboardParticles.h
    Include/W3DDevice/GameClient/W3DTerrainParticles.h
    Include/W3DDevice/GameClient/W3DTerrainTracks.h
    Include/W3DDevice/GameClient/W3DTerrainVisual.h
    Include/W3DDevice/GameClient/W3DTreeBuffer.h
    Include/W3DDevice/GameClient/W3DVideoBuffer.h
    Include/W3DDevice/GameClient/W3DView.h
    Include/W3DDevice/GameClient/W3DLayerFrame.h
    Include/W3DDevice/GameClient/W3DLayerMeshDraw.h
    Include/W3DDevice/GameClient/W3DLayerRenderCache.h
    Include/W3DDevice/GameClient/W3DLayerShadows.h
    Include/W3DDevice/GameClient/W3DLayerTerrainDraw.h
    Include/W3DDevice/GameClient/W3DLayerTerrainScene.h
    Include/W3DDevice/GameClient/W3DLayerPost.h
    Include/W3DDevice/GameClient/W3DLayerTextureState.h
    Include/W3DDevice/GameClient/W3DLayerTextures.h
    Include/W3DDevice/GameClient/W3DShaderLibrary.h
    Include/W3DDevice/GameClient/W3DPictureDump.h
    Include/W3DDevice/GameClient/W3DScreenshot.h
#    Include/W3DDevice/GameClient/W3DVolumetricShadow.h
    Include/W3DDevice/GameClient/W3DWater.h
    Include/W3DDevice/GameClient/W3DWaterTracks.h
#    Include/W3DDevice/GameClient/W3DWaypointBuffer.h
#    Include/W3DDevice/GameClient/W3DWebBrowser.h
    Include/W3DDevice/GameClient/WorldHeightMap.h
    Include/W3DDevice/GameClient/HeightMapSamples.h
#    Include/W3DDevice/GameLogic/W3DGameLogic.h
#    Include/W3DDevice/GameLogic/W3DGhostObject.h
#    Include/W3DDevice/GameLogic/W3DTerrainLogic.h
    Source/W3DDevice/Common/System/W3DFunctionLexicon.cpp
    Source/W3DDevice/Common/System/W3DRadar.cpp
    Source/W3DDevice/GameClient/LayerRadarTextures.cpp
    Source/W3DDevice/GameClient/LayerRadarTextures.h
    Source/W3DDevice/Common/Thing/W3DModuleFactory.cpp
    Source/W3DDevice/Common/Thing/W3DThingFactory.cpp
    Source/W3DDevice/Common/W3DConvert.cpp
    Source/W3DDevice/GameClient/BaseHeightMap.cpp
    Source/W3DDevice/GameClient/CameraShakeSystem.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DDebrisDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DDefaultDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DBuffDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DLaserDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DModelDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DScriptedModelDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DHordeModelDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DProjectileStreamDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DPropDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DFloorDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DQuadrupedDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DSailModelDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DStreakDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DLightDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DTornadoDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DRopeDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DSupplyDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DTankDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DTreeDraw.cpp
    Source/W3DDevice/GameClient/Drawable/Draw/W3DTruckDraw.cpp
    Source/W3DDevice/GameClient/FlatHeightMap.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DCheckBox.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DComboBox.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DHorizontalSlider.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DListBox.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DProgressBar.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DPushButton.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DRadioButton.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DStaticText.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DTabControl.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DTextEntry.cpp
    Source/W3DDevice/GameClient/GUI/Gadget/W3DVerticalSlider.cpp
    Source/W3DDevice/GameClient/GUI/GUICallbacks/W3DControlBar.cpp
    Source/W3DDevice/GameClient/GUI/GUICallbacks/W3DMainMenu.cpp
    Source/W3DDevice/GameClient/GUI/GUICallbacks/W3DMOTD.cpp
    Source/W3DDevice/GameClient/GUI/W3DGameFont.cpp
    Source/W3DDevice/GameClient/GUI/W3DGameWindow.cpp
    Source/W3DDevice/GameClient/GUI/W3DGameWindowManager.cpp
    Source/W3DDevice/GameClient/HeightMap.cpp
#    Source/W3DDevice/GameClient/Shadow/W3DBufferManager.cpp
#    Source/W3DDevice/GameClient/Shadow/W3DProjectedShadow.cpp
#    Source/W3DDevice/GameClient/Shadow/W3DShadow.cpp
#    Source/W3DDevice/GameClient/Shadow/W3DVolumetricShadow.cpp
    Source/W3DDevice/GameClient/TerrainTex.cpp
    Source/W3DDevice/GameClient/TileData.cpp
#    Source/W3DDevice/GameClient/W3DAssetManager.cpp
#    Source/W3DDevice/GameClient/W3DAssetManagerExposed.cpp
#    Source/W3DDevice/GameClient/W3DBibBuffer.cpp
#    Source/W3DDevice/GameClient/W3DBridgeBuffer.cpp
    Source/W3DDevice/GameClient/W3DDebugDisplay.cpp
    Source/W3DDevice/GameClient/W3DDebugIcons.cpp
    Source/W3DDevice/GameClient/W3DDisplay.cpp
    Source/W3DDevice/GameClient/W3DDisplayString.cpp
    Source/W3DDevice/GameClient/W3DDisplayStringManager.cpp
#    Source/W3DDevice/GameClient/W3DDynamicLight.cpp
#    Source/W3DDevice/GameClient/W3DFileSystem.cpp
#    Source/W3DDevice/GameClient/W3DGameClient.cpp
#    Source/W3DDevice/GameClient/W3DInGameUI.cpp
    Source/W3DDevice/GameClient/W3DMouse.cpp
    Source/W3DDevice/GameClient/LayerUiBatch.cpp
    Source/W3DDevice/GameClient/LayerUiBatch.h
    Source/W3DDevice/GameClient/LayerGlyphPage.cpp
    Source/W3DDevice/GameClient/LayerGlyphPage.h
    Source/W3DDevice/GameClient/LayerCursorPass.cpp
    Source/W3DDevice/GameClient/LayerCursorPass.h
    Source/W3DDevice/GameClient/W3DParticleSys.cpp
    Source/W3DDevice/GameClient/W3DPostProcess.cpp
    Source/W3DDevice/GameClient/W3DRetailPostEffect.cpp
    Source/W3DDevice/GameClient/W3DRetailGpuParticles.cpp
    Source/W3DDevice/GameClient/RetailEffectCapture.cpp
    Source/W3DDevice/GameClient/RetailShaderDump.cpp
    Source/W3DDevice/GameClient/RetailEffectDraw.cpp
    Source/W3DDevice/GameClient/W3DRetailTerrain.cpp
    Source/W3DDevice/GameClient/W3DRetailNormalMapped.cpp
    Source/W3DDevice/GameClient/RetailShadowLayerSpec.cpp
    Source/W3DDevice/GameClient/RetailTerrainShadow.cpp
#    Source/W3DDevice/GameClient/W3DPoly.cpp
    Source/W3DDevice/GameClient/W3DProfilerFrameCapture.cpp
    Source/W3DDevice/GameClient/W3DPropBuffer.cpp
    Source/W3DDevice/GameClient/W3DScorch.cpp
#    Source/W3DDevice/GameClient/W3DRoadBuffer.cpp
#    Source/W3DDevice/GameClient/W3DScene.cpp
    Source/W3DDevice/GameClient/W3DShaderManager.cpp
#    Source/W3DDevice/GameClient/W3DShroud.cpp
    Source/W3DDevice/GameClient/W3DSmudge.cpp
    Source/W3DDevice/GameClient/SmudgeBackdropPass.cpp
    Source/W3DDevice/GameClient/SmudgeBackdropPass.h
    Source/W3DDevice/GameClient/W3DSnow.cpp
#    Source/W3DDevice/GameClient/W3DStatusCircle.cpp
    Source/W3DDevice/GameClient/W3DTerrainBackground.cpp
    Source/W3DDevice/GameClient/W3DBillboardParticles.cpp
    Source/W3DDevice/GameClient/W3DTerrainParticles.cpp
    Source/W3DDevice/GameClient/W3DTerrainTracks.cpp
    Source/W3DDevice/GameClient/W3DTerrainVisual.cpp
    Source/W3DDevice/GameClient/W3DTreeBuffer.cpp
    Source/W3DDevice/GameClient/W3DVideoBuffer.cpp
    Source/W3DDevice/GameClient/LayerVideoFrame.cpp
    Source/W3DDevice/GameClient/LayerVideoFrame.h
    Source/W3DDevice/GameClient/W3DView.cpp
    Source/W3DDevice/GameClient/W3DLayerBuffers.cpp
    Source/W3DDevice/GameClient/W3DLayerFrame.cpp
    Source/W3DDevice/GameClient/W3DLayerMeshDraw.cpp
    Source/W3DDevice/GameClient/W3DLayerRenderCache.cpp
    Source/W3DDevice/GameClient/W3DLayerShadows.cpp
    Source/W3DDevice/GameClient/W3DLayerTerrainDraw.cpp
    Source/W3DDevice/GameClient/W3DLayerTerrainScene.cpp
    Source/W3DDevice/GameClient/W3DLayerMeshPrewarm.cpp
    Source/W3DDevice/GameClient/W3DLayerInterface.cpp
    Source/W3DDevice/GameClient/W3DLayerInterface.h
    Source/W3DDevice/GameClient/W3DLayerPost.cpp
    Source/W3DDevice/GameClient/W3DLayerTextures.cpp
    Source/W3DDevice/GameClient/W3DLayerTextures9.cpp
    Source/W3DDevice/GameClient/W3DTextureAudit.cpp
    Source/W3DDevice/GameClient/W3DShaderLibrary.cpp
    Source/W3DDevice/GameClient/W3DPictureDump.cpp
    Source/W3DDevice/GameClient/W3DScreenshot.cpp
    Source/W3DDevice/GameClient/stb_image_write_impl.cpp
#    Source/W3DDevice/GameClient/W3dWaypointBuffer.cpp
#    Source/W3DDevice/GameClient/W3DWebBrowser.cpp
    Source/W3DDevice/GameClient/Water/W3DWater.cpp
    Source/W3DDevice/GameClient/Water/W3DRetailWater.cpp
    Source/W3DDevice/GameClient/Water/W3DRetailWaterReflection.cpp
    Source/W3DDevice/GameClient/Water/W3DRetailWaterReflection.h
    Source/W3DDevice/GameClient/Water/RetailWaterReflectionPass.cpp
    Source/W3DDevice/GameClient/Water/RetailWaterReflectionPass.h
    Source/W3DDevice/GameClient/Water/RetailWaterReflectionScene.cpp
    Source/W3DDevice/GameClient/Water/RetailWaterReflectionScene.h
    Source/W3DDevice/GameClient/Water/RetailPcaWaterPass.cpp
    Source/W3DDevice/GameClient/Water/RetailPcaWaterPass.h
    Source/W3DDevice/GameClient/Water/W3DWaterTracks.cpp
    Source/W3DDevice/GameClient/WorldHeightMap.cpp
#    Source/W3DDevice/GameLogic/W3DGameLogic.cpp
#    Source/W3DDevice/GameLogic/W3DGhostObject.cpp
#    Source/W3DDevice/GameLogic/W3DTerrainLogic.cpp
)

# GeneralsX @build BenderAI 13/02/2026 Platform-specific file implementations
if(WIN32)
    # Windows-specific files (use Windows API for filesystem)
    list(APPEND GAMEENGINEDEVICE_SRC
        Include/MilesAudioDevice/MilesAudioManager.h
        Include/VideoDevice/Bink/BinkVideoPlayer.h
        Include/Win32Device/Common/Win32LANInterface.h
        Include/Win32Device/Common/Win32LocalFile.h
        Include/Win32Device/Common/Win32LocalFileSystem.h
        Source/MilesAudioDevice/MilesAudioManager.cpp
        Source/VideoDevice/Bink/BinkVideoPlayer.cpp
        Source/Win32Device/Common/Win32LANInterface.cpp
        Source/Win32Device/Common/Win32LocalFile.cpp
        Source/Win32Device/Common/Win32LocalFileSystem.cpp
#        Source/Win32Device/Common/Win32OSDisplay.cpp
#        Source/Win32Device/GameClient/Win32DIKeyboard.cpp
    )
else()
    # GeneralsX @refactor Mr. Meesseeks 17/09/2026 POSIX network interface implementation
    list(APPEND GAMEENGINEDEVICE_SRC
        Include/StdDevice/Common/StdLANInterface.h
        Source/StdDevice/Common/StdLANInterface.cpp
    )
endif()

# Add C++ 17 FileSystem implementation for non-VS6 builds
if(NOT IS_VS6_BUILD)
    list(APPEND GAMEENGINEDEVICE_SRC
        Include/StdDevice/Common/StdLocalFile.h
        Include/StdDevice/Common/StdLocalFileSystem.h
        Source/StdDevice/Common/StdLocalFile.cpp
        Source/StdDevice/Common/StdLocalFileSystem.cpp
    )
endif()

add_library(corei_gameenginedevice_private INTERFACE)
add_library(corei_gameenginedevice_public INTERFACE)

target_sources(corei_gameenginedevice_private INTERFACE ${GAMEENGINEDEVICE_SRC})

target_include_directories(corei_gameenginedevice_public INTERFACE
    Include
)

target_link_libraries(corei_gameenginedevice_private INTERFACE
    corei_always
    corei_main
    stb
)

# GeneralsX @build BenderAI 13/02/2026 Platform-specific multimedia stubs
target_link_libraries(corei_gameenginedevice_public INTERFACE
    corei_gameengine_public
    core_retail_shader_cross
)

if(WIN32)
    target_link_libraries(corei_gameenginedevice_public INTERFACE
        deps_bink
        d3d8lib
        deps_miles
    )
endif()

# GeneralsX @build BenderAI 13/02/2026 OpenAL audio library for Linux
# GeneralsX @bugfix fbraz 10/03/2026 Use FetchContent target when available, fallback to find_package
# GeneralsX @refactor fbraz3 31/03/2026 OpenALAudioDevice moved from GeneralsMD to Core (shared by Generals and Zero Hour)
if(SAGE_USE_OPENAL)
    if(TARGET OpenAL::OpenAL)
        # FetchContent-provided openal-soft: interface includes propagated via target
        target_link_libraries(corei_gameenginedevice_public INTERFACE OpenAL::OpenAL)
    else()
        # System install of OpenAL (Linux with libopenal-dev, etc.)
        find_package(OpenAL REQUIRED)
        target_include_directories(corei_gameenginedevice_public INTERFACE ${OPENAL_INCLUDE_DIR})
        target_link_libraries(corei_gameenginedevice_public INTERFACE ${OPENAL_LIBRARY})
    endif()

    target_sources(corei_gameenginedevice_private INTERFACE
        Include/OpenALAudioDevice/OpenALAudioManager.h
        Include/OpenALAudioDevice/OpenALAudioStream.h
        Source/OpenALAudioDevice/OpenALAudioManager.cpp
        Source/OpenALAudioDevice/OpenALAudioStream.cpp
        Source/OpenALAudioDevice/OpenALAudioCache.cpp
    )
    # OpenALAudioCache.h is a private header co-located with its source
    target_include_directories(corei_gameenginedevice_private INTERFACE
        ${CMAKE_CURRENT_SOURCE_DIR}/Source/OpenALAudioDevice
    )
    # FFmpegFile.cpp is required by OpenALAudioCache for audio decoding;
    # add it here when RTS_BUILD_OPTION_FFMPEG has not already provided it.
    if(NOT RTS_BUILD_OPTION_FFMPEG)
        target_sources(corei_gameenginedevice_private INTERFACE
            Source/VideoDevice/FFmpeg/FFmpegFile.cpp
        )
    endif()
endif()

# GeneralsX @feature fbraz 11/06/2026 MiniAudio audio library (alternative to OpenAL)
# miniaudio is a single-header C library that replaces OpenAL + FFmpeg for audio decoding/playback.
# Reference: https://miniaud.io/
# Reference: https://github.com/feliwir/CnC_Generals_Zero_Hour (MiniAudio backend by Stephan Vedder)
if(SAGE_USE_MINIAUDIO)
    if(NOT TARGET miniaudio_lib)
        message(FATAL_ERROR "SAGE_USE_MINIAUDIO is ON but miniaudio_lib target not found. Include cmake/miniaudio.cmake first.")
    endif()

    target_link_libraries(corei_gameenginedevice_public INTERFACE miniaudio_lib miniaudio_reverb)

    target_sources(corei_gameenginedevice_private INTERFACE
        Include/MiniAudioDevice/MiniAudioManager.h
        Include/MiniAudioDevice/MiniAudioReverb.h
        Include/MiniAudioDevice/MiniAudioStream.h
        Source/MiniAudioDevice/MiniAudioManager.cpp
        Source/MiniAudioDevice/MiniAudioReverb.cpp
        Source/MiniAudioDevice/MiniAudioStream.cpp
    )
endif()

if(RTS_BUILD_OPTION_FFMPEG)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavcodec libavformat libavutil libswscale)

    if(FFMPEG_FOUND)
        target_sources(corei_gameenginedevice_private INTERFACE
            Include/VideoDevice/FFmpeg/FFmpegFile.h
            Include/VideoDevice/FFmpeg/FFmpegVideoPlayer.h
            Source/VideoDevice/FFmpeg/FFmpegFile.cpp
            Source/VideoDevice/FFmpeg/FFmpegVideoPlayer.cpp
        )
        target_include_directories(corei_gameenginedevice_private INTERFACE ${FFMPEG_INCLUDE_DIRS})
        target_link_libraries(corei_gameenginedevice_private INTERFACE PkgConfig::FFMPEG)
        target_compile_definitions(corei_gameenginedevice_public INTERFACE RTS_HAS_FFMPEG)
    endif()
endif()
