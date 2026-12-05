set(render_dir ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)
set(render_test_dir ${PROJECT_SOURCE_DIR}/Tests/Google/Core/Libraries/WW3D2)
add_executable(z_render_test
    FrameMathTest.cpp
    RenderMemoryPoolsTest.cpp
    RenderPipelineCacheTest.cpp
    RenderPipelineListTest.cpp
    RenderUniformLayoutTest.cpp
    ${render_test_dir}/RenderEffectLayoutsTest.cpp
    ${render_test_dir}/RenderTextureConvertTest.cpp
    ${render_test_dir}/RenderTextureDirtyRectTest.cpp
    ${render_test_dir}/RenderTextureFormatTest.cpp
    ${render_test_dir}/RenderStateSnapshotTest.cpp
    ${render_test_dir}/RenderVertexElementsTest.cpp
    ${render_dir}/FrameMath.cpp
    ${render_dir}/Backend/RenderMemoryPools.cpp
    ${render_dir}/RenderEffectLayouts.cpp
    ${render_dir}/RenderPipelineCache.cpp
    ${render_dir}/RenderPipelineList.cpp
    ${render_dir}/RenderStateSnapshot.cpp
    ${render_dir}/RenderTextureConvert.cpp
    ${render_dir}/RenderTextureDesc.cpp
    ${render_dir}/RenderTextureDirtyRect.cpp
    ${render_dir}/RenderTextureFormat.cpp
    ${render_dir}/RenderVertexElements.cpp
)
target_include_directories(z_render_test PRIVATE ${render_dir}
    ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas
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
    target_link_libraries(z_render_test PRIVATE core_render_vulkan)
endif()
if(APPLE OR TARGET core_render_vulkan)
    target_sources(z_render_test PRIVATE RenderTerrainTest.cpp RenderFixedNullTextureTest.cpp RenderPostChainTest.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/RetailShadowLayerSpec.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerPost.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerRenderCache.cpp
        ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Source/W3DDevice/GameClient/W3DLayerTerrainDraw.cpp
        ${render_dir}/RetailPass.cpp ${render_dir}/retailfx.cpp ${render_dir}/retailfxprogram.cpp ${render_dir}/retailfxstate.cpp)
    target_include_directories(z_render_test PRIVATE ${PROJECT_SOURCE_DIR}/Core/GameEngineDevice/Include ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas)
    target_link_libraries(z_render_test PRIVATE core_retail_shader core_retail_shader_cross)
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
add_test(NAME z_render_test COMMAND z_render_test)
