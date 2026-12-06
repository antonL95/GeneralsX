set(SHADER_TRIAL_VULKAN_SDK "$ENV{HOME}/VulkanSDK/1.4.363.0/macOS" CACHE PATH "Vulkan SDK used by the shader trial")

add_executable(retail_shader_trial
    Capture.cpp
    Capture.h
    CaptureLayout.cpp
    CaptureLayout.h
    Compare.cpp
    Compare.h
    FixedWays.cpp
    FixedWays.h
    GpuRun.h
    Main.cpp
    Reference.cpp
    Reference.h
    Sm.cpp
    Sm.h
    SpirvPatch.cpp
    SpirvPatch.h
    VulkanRun.cpp
    Ways.cpp
    Ways.h
)

target_compile_features(retail_shader_trial PRIVATE cxx_std_20)
target_link_libraries(retail_shader_trial PRIVATE core_retail_shader_cross)
if(APPLE)
    target_sources(retail_shader_trial PRIVATE MetalRun.mm)
    set_source_files_properties(MetalRun.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc")
    target_include_directories(retail_shader_trial PRIVATE ${SHADER_TRIAL_VULKAN_SDK}/include)
    target_link_libraries(retail_shader_trial PRIVATE
        "-framework Metal"
        "-framework Foundation"
    )
else()
    find_package(Vulkan REQUIRED)
    target_sources(retail_shader_trial PRIVATE MetalAbsent.cpp)
    target_link_libraries(retail_shader_trial PRIVATE Vulkan::Vulkan)
endif()

if(NOT APPLE)
    return()
endif()

add_executable(retail_shader_coverage
    Coverage.cpp
    DumpPrograms.cpp
    DumpPrograms.h
    CoverageMetal.h
    CoverageMetal.mm
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfx.cpp
)
target_compile_features(retail_shader_coverage PRIVATE cxx_std_20)
set_source_files_properties(CoverageMetal.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc")
target_include_directories(retail_shader_coverage PRIVATE
    ${SHADER_TRIAL_VULKAN_SDK}/include
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2
)
target_link_libraries(retail_shader_coverage PRIVATE
    core_retail_shader_cross
    "-framework Metal"
    "-framework Foundation"
    ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools.a
)

add_executable(retail_shader_device
    BuilderSample.cpp
    BuilderSample.h
    Capture.cpp
    Capture.h
    DeviceCheck.cpp
    DeviceCheck.h
    DeviceMain.cpp
    FixedSynthetic.cpp
    FixedSynthetic.h
    PostTokens.h
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RetailPass.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfx.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxprogram.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxstate.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderDevice.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderPipelineCache.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderPipelineList.cpp
)
target_compile_features(retail_shader_device PRIVATE cxx_std_20)
target_include_directories(retail_shader_device PRIVATE ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2 ${SHADER_TRIAL_VULKAN_SDK}/include)
target_link_libraries(retail_shader_device PRIVATE core_render_metal core_retail_shader_cross ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools.a)
target_compile_definitions(retail_shader_device PRIVATE GENERALSX_RENDER_METAL)

add_executable(retail_shader_coldstart
    BuilderSample.cpp
    BuilderSample.h
    Capture.cpp
    Capture.h
    ColdStartMain.cpp
    DeviceCheck.cpp
    DeviceCheck.h
    FixedSynthetic.cpp
    FixedSynthetic.h
    PostTokens.h
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RetailPass.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfx.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxprogram.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxstate.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderDevice.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderPipelineCache.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderPipelineList.cpp
)
target_compile_features(retail_shader_coldstart PRIVATE cxx_std_20)
target_include_directories(retail_shader_coldstart PRIVATE ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2 ${SHADER_TRIAL_VULKAN_SDK}/include)
target_link_libraries(retail_shader_coldstart PRIVATE core_render_metal core_retail_shader_cross ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools.a)
target_compile_definitions(retail_shader_coldstart PRIVATE GENERALSX_RENDER_METAL)

add_executable(retail_shader_writer
    Capture.cpp
    Capture.h
    DumpPrograms.cpp
    DumpPrograms.h
    FixedSynthetic.cpp
    FixedSynthetic.h
    MslContraction.cpp
    MslContraction.h
    ProbePatch.cpp
    ProbePatch.h
    SpirvReflect.cpp
    SpirvReflect.h
    SpirvShape.cpp
    SpirvShape.h
    WriterDraw.cpp
    WriterDraw.h
    WriterMain.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfx.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/RenderDevice.cpp
)
target_compile_features(retail_shader_writer PRIVATE cxx_std_20)
target_include_directories(retail_shader_writer PRIVATE
    ${SHADER_TRIAL_VULKAN_SDK}/include
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2
)
target_link_libraries(retail_shader_writer PRIVATE core_render_metal core_retail_shader_cross ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools-opt.a ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools.a)
target_compile_definitions(retail_shader_writer PRIVATE GENERALSX_RENDER_METAL)

add_executable(retail_shader_ffkeys
    Capture.cpp
    Capture.h
    FixedDescribe.cpp
    FixedDescribe.h
    FixedKeysMain.cpp
    FixedSynthetic.cpp
    FixedSynthetic.h
)
target_compile_features(retail_shader_ffkeys PRIVATE cxx_std_20)
target_link_libraries(retail_shader_ffkeys PRIVATE core_retail_shader)

add_executable(retail_shader_postglsl
    PostGlslMain.cpp
    PostTokens.h
)
target_compile_features(retail_shader_postglsl PRIVATE cxx_std_20)
target_link_libraries(retail_shader_postglsl PRIVATE core_retail_shader)

find_package(glslang CONFIG REQUIRED)
add_executable(retail_shader_handwritten_spirv
    HandWrittenSpirvMain.cpp
)
target_compile_features(retail_shader_handwritten_spirv PRIVATE cxx_std_20)
target_link_libraries(retail_shader_handwritten_spirv PRIVATE core_retail_shader_cross)
target_include_directories(retail_shader_handwritten_spirv PRIVATE $<TARGET_PROPERTY:glslang::glslang,INTERFACE_INCLUDE_DIRECTORIES>)

add_executable(retail_shader_metal_contraction
    MetalContractionMain.mm
)
target_compile_features(retail_shader_metal_contraction PRIVATE cxx_std_20)
set_source_files_properties(MetalContractionMain.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc;-ffp-contract=off")
target_link_libraries(retail_shader_metal_contraction PRIVATE "-framework Metal" "-framework Foundation")

add_executable(retail_shader_state_census
    Big.cpp
    Big.h
    Effects.cpp
    Effects.h
    StateCensus.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfx.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxprogram.cpp
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2/retailfxstate.cpp
)
target_compile_features(retail_shader_state_census PRIVATE cxx_std_20)
target_include_directories(retail_shader_state_census PRIVATE ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)
target_link_libraries(retail_shader_state_census PRIVATE core_retail_shader)
