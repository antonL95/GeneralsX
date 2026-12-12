set(render_dir ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)
set(render_test_dir ${PROJECT_SOURCE_DIR}/Tests/Google/Core/Libraries/WW3D2)
add_executable(z_render_test
    FrameMathTest.cpp
    RenderMemoryPoolsTest.cpp
    RenderNativeResourcesTest.cpp
    RenderLayerParticlesTest.cpp
    RenderPipelineCacheTest.cpp
    RenderPipelineListTest.cpp
    RenderSortBatchesTest.cpp
    SpikeLogTest.cpp
    RenderUniformLayoutTest.cpp
    ${render_test_dir}/RenderEffectLayoutsTest.cpp
    ${render_test_dir}/RenderTextureConvertTest.cpp
    ${render_test_dir}/RenderTextureDirtyRectTest.cpp
    ${render_test_dir}/RenderTextureFormatTest.cpp
    ${render_test_dir}/RenderStateSnapshotTest.cpp
    ${render_test_dir}/RenderVertexElementsTest.cpp
    ${render_dir}/FrameMath.cpp
    ${render_dir}/NativeResources.cpp
    ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/LayerParticleGeometry.cpp
    ${render_dir}/Backend/RenderMemoryPools.cpp
    ${render_dir}/RenderEffectLayouts.cpp
    ${render_dir}/RenderPipelineCache.cpp
    ${render_dir}/RenderPipelineList.cpp
    ${render_dir}/RenderSortBatches.cpp
    ${PROJECT_SOURCE_DIR}/GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2/renderspikelog.cpp
    ${render_dir}/RenderStateSnapshot.cpp
    ${render_dir}/RenderTextureConvert.cpp
    ${render_dir}/RenderTextureDesc.cpp
    ${render_dir}/RenderTextureDirtyRect.cpp
    ${render_dir}/RenderTextureFormat.cpp
    ${render_dir}/RenderVertexElements.cpp
)
target_include_directories(z_render_test PRIVATE ${render_dir}
    ${PROJECT_SOURCE_DIR}/GeneralsMD/Code/Libraries/Source/WWVegas/WW3D2
    ${render_dir}/../WWLib
    ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas
    ${PROJECT_SOURCE_DIR}/Core/GameEngine/Include
    ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Include)
target_link_libraries(z_render_test PRIVATE GTest::gtest_main)
if(APPLE)
    target_sources(z_render_test PRIVATE RenderDeviceTest.cpp ${render_dir}/RenderDevice.cpp RenderTextureDeviceTest.cpp RenderPacked16Test.cpp RenderSkinStreamsTest.cpp ${render_dir}/RenderSkinStreams.cpp RenderHeldArraysTest.cpp ${render_dir}/RenderHeldArrays.cpp MetalClipTest.mm)
    target_sources(z_render_test PRIVATE RenderBlockDecodeTest.cpp)
    set_source_files_properties(MetalClipTest.mm PROPERTIES COMPILE_OPTIONS -fobjc-arc)
    target_compile_definitions(z_render_test PRIVATE GENERALSX_RENDER_METAL)
    target_link_libraries(z_render_test PRIVATE core_render_metal)
elseif(TARGET core_render_vulkan)
    target_sources(z_render_test PRIVATE RenderDeviceTest.cpp ${render_dir}/RenderDevice.cpp RenderSkinStreamsTest.cpp
        ${render_dir}/RenderSkinStreams.cpp RenderHeldArraysTest.cpp ${render_dir}/RenderHeldArrays.cpp)
    target_compile_definitions(z_render_test PRIVATE GENERALSX_RENDER_VULKAN RENDER_TEST_BACKEND=Vulkan
        RENDER_TEST_BACKEND_NAME="vulkan")
    target_sources(z_render_test PRIVATE VulkanDeviceTest.cpp RenderTextureDeviceTest.cpp RenderPacked16Test.cpp RenderBlockDecodeTest.cpp)
    target_sources(z_render_test PRIVATE VulkanShadersTest.cpp)
    target_link_libraries(z_render_test PRIVATE core_render_vulkan)
    set(shader_trial_dir ${PROJECT_SOURCE_DIR}/ShaderTrial)
    add_executable(retail_shader_device_vulkan
        ${shader_trial_dir}/BuilderSample.cpp
        ${shader_trial_dir}/Capture.cpp
        ${shader_trial_dir}/DeviceCheck.cpp
        ${shader_trial_dir}/DeviceMain.cpp
        ${shader_trial_dir}/FixedSynthetic.cpp
        ${render_dir}/RetailPass.cpp
        ${render_dir}/retailfx.cpp
        ${render_dir}/retailfxprogram.cpp
        ${render_dir}/retailfxstate.cpp
        ${render_dir}/RenderDevice.cpp
        ${render_dir}/RenderPipelineCache.cpp
        ${render_dir}/RenderPipelineList.cpp
    )
    target_compile_features(retail_shader_device_vulkan PRIVATE cxx_std_20)
    target_include_directories(retail_shader_device_vulkan PRIVATE ${render_dir} ${shader_trial_dir})
    target_link_libraries(retail_shader_device_vulkan PRIVATE core_render_vulkan core_retail_shader_cross)
    target_compile_definitions(retail_shader_device_vulkan PRIVATE GENERALSX_RENDER_VULKAN DEVICE_CHECK_BACKEND=Vulkan)
endif()
if(APPLE OR TARGET core_render_vulkan)
    find_program(GENERALSX_TEST_GLSLANG_VALIDATOR glslangValidator REQUIRED)
    target_sources(z_render_test PRIVATE TestGlslCompiler.cpp RenderBuiltinSpirvTest.cpp)
    if(TARGET retail_shader_device_vulkan)
        target_sources(retail_shader_device_vulkan PRIVATE TestGlslCompiler.cpp)
    endif()
    add_dependencies(z_render_test layer_builtin_spirv)
    target_include_directories(z_render_test PRIVATE "${CMAKE_BINARY_DIR}/generated_shaders")
    set_property(SOURCE TestGlslCompiler.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "GENERALSX_TEST_GLSLANG_VALIDATOR=\"${GENERALSX_TEST_GLSLANG_VALIDATOR}\"")
    set_property(SOURCE RenderBuiltinSpirvTest.cpp APPEND PROPERTY COMPILE_DEFINITIONS
        "GENERALSX_BUILTIN_SHADER_DIR=\"${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/Shaders\"")
    set(game_client_dir ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient)
    target_sources(z_render_test PRIVATE RenderLayerUiBatchTest.cpp ${game_client_dir}/LayerUiBatch.cpp
        RenderLayerGlyphPageTest.cpp ${game_client_dir}/LayerGlyphPage.cpp)
    target_sources(z_render_test PRIVATE RenderLayerCursorTest.cpp ${game_client_dir}/LayerCursorPass.cpp)
    target_sources(z_render_test PRIVATE RenderLayerVideoTest.cpp ${game_client_dir}/LayerVideoFrame.cpp)
    target_sources(z_render_test PRIVATE RenderLayerRadarTest.cpp ${game_client_dir}/LayerRadarTextures.cpp)
    target_sources(z_render_test PRIVATE RenderLayerParticleDeviceTest.cpp
        ${game_client_dir}/LayerParticles.cpp ${game_client_dir}/LayerParticleMotion.cpp)
    target_sources(z_render_test PRIVATE RenderSmudgeBackdropTest.cpp ${game_client_dir}/SmudgeBackdropPass.cpp)
    target_include_directories(z_render_test PRIVATE ${game_client_dir} ${render_dir}/..
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Include)
endif()
if(APPLE OR TARGET core_render_vulkan)
    target_sources(z_render_test PRIVATE RenderTerrainTest.cpp PipelineListEngineTest.cpp RenderFixedNullTextureTest.cpp RenderPostChainTest.cpp
        RenderPostShaderTest.cpp RenderInstanceUniformsTest.cpp RenderMeshRunsTest.cpp ${render_dir}/RenderMeshRuns.cpp
        RenderInstanceBatchesTest.cpp RetailMeshRecipeTest.cpp ${render_dir}/RenderInstanceBatches.cpp
        ${game_client_dir}/RetailMeshRecipe.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/RetailShadowLayerSpec.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerPost.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerRenderCache.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerTerrainDraw.cpp
        ${render_dir}/RetailPass.cpp ${render_dir}/retailfx.cpp ${render_dir}/retailfxprogram.cpp ${render_dir}/retailfxstate.cpp)
    target_include_directories(z_render_test PRIVATE ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Include ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas)
    target_link_libraries(z_render_test PRIVATE core_retail_shader_cross)
endif()
if(APPLE OR TARGET core_render_vulkan)
    set(water_dir ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/Water)
    target_sources(z_render_test PRIVATE RenderWaterReflectionTest.cpp RenderPcaWaterTest.cpp
        ${water_dir}/RetailWaterReflectionPass.cpp ${water_dir}/RetailWaterReflectionScene.cpp
        ${water_dir}/RetailPcaWaterPass.cpp
        ${PROJECT_SOURCE_DIR}/ShaderTrial/Capture.cpp)
    target_include_directories(z_render_test PRIVATE ${water_dir} ${render_dir}/..
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Include ${PROJECT_SOURCE_DIR}/ShaderTrial)
endif()
if(APPLE OR TARGET core_render_vulkan)
    target_sources(z_render_test PRIVATE RenderLegacyGlyphSampleTest.cpp
        RenderSkinGeometryTest.cpp RenderBonePalettesTest.cpp
        ${render_dir}/RenderSkinGeometry.cpp ${render_dir}/RenderBonePalettes.cpp)
    target_include_directories(z_render_test PRIVATE ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/Lib/Include)
    target_compile_definitions(z_render_test PRIVATE DISABLE_GAMEMEMORY)
    target_link_libraries(z_render_test PRIVATE deps_utility deps_precompiled core_config)
    set_property(SOURCE RenderLegacyGlyphSampleTest.cpp APPEND PROPERTY INCLUDE_DIRECTORIES "${render_dir}/../WWLib")
endif()
add_test(NAME z_render_test COMMAND z_render_test)
