set(SHADER_TRIAL_VULKAN_SDK "$ENV{HOME}/VulkanSDK/1.4.363.0/macOS" CACHE PATH "Vulkan SDK used by the shader trial")

add_executable(retail_shader_trial
    Capture.cpp
    Capture.h
    CaptureLayout.cpp
    CaptureLayout.h
    Compare.cpp
    Compare.h
    Dxso.cpp
    Dxso.h
    FixedDxvkBridge.h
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
        ${SHADER_TRIAL_VULKAN_SDK}/lib/libMoltenVK.dylib
    )
    set_target_properties(retail_shader_trial PROPERTIES BUILD_RPATH ${SHADER_TRIAL_VULKAN_SDK}/lib)
else()
    find_package(Vulkan REQUIRED)
    target_sources(retail_shader_trial PRIVATE MetalAbsent.cpp)
    target_link_libraries(retail_shader_trial PRIVATE Vulkan::Vulkan)
endif()

if(NOT dxvk_SOURCE_DIR OR NOT DXVK_BUILD_DIR)
    message(FATAL_ERROR "The shader trial needs the DXVK source and build folders from cmake/dx8.cmake")
endif()
set(SHADER_TRIAL_DXVK_SOURCE ${dxvk_SOURCE_DIR})
set(SHADER_TRIAL_DXVK_BUILD ${DXVK_BUILD_DIR})
add_library(retail_shader_trial_dxso OBJECT DxsoBridge.cpp DxsoBridge.h)
if(NOT APPLE)
    target_sources(retail_shader_trial_dxso PRIVATE DxvkLogger.cpp)
endif()
target_compile_features(retail_shader_trial_dxso PRIVATE cxx_std_17)
target_compile_definitions(retail_shader_trial_dxso PRIVATE DXVK_WSI_SDL3 DXVK_WSI_SDL2)
target_compile_options(retail_shader_trial_dxso PRIVATE -Wno-unused-parameter -Wno-missing-field-initializers -Wno-suggest-override -Wno-nontrivial-memcall)
target_include_directories(retail_shader_trial_dxso BEFORE PRIVATE
    ${SHADER_TRIAL_DXVK_SOURCE}/src
    ${SHADER_TRIAL_DXVK_BUILD}/include
    ${SHADER_TRIAL_DXVK_SOURCE}/include
    ${SHADER_TRIAL_DXVK_SOURCE}/include/vulkan/include
    ${SHADER_TRIAL_DXVK_SOURCE}/include/spirv/include
    ${SHADER_TRIAL_DXVK_SOURCE}/include/native
    ${SHADER_TRIAL_DXVK_SOURCE}/include/native/windows
    ${SHADER_TRIAL_DXVK_SOURCE}/include/native/directx
)
target_sources(retail_shader_trial PRIVATE $<TARGET_OBJECTS:retail_shader_trial_dxso>)
add_library(retail_shader_trial_ffdxvk OBJECT FixedDxvkBridge.cpp FixedDxvkBridge.h)
target_compile_features(retail_shader_trial_ffdxvk PRIVATE cxx_std_20)
target_compile_definitions(retail_shader_trial_ffdxvk PRIVATE DXVK_WSI_SDL3 DXVK_WSI_SDL2)
target_compile_options(retail_shader_trial_ffdxvk PRIVATE -Wno-unused-parameter -Wno-missing-field-initializers -Wno-suggest-override -Wno-nontrivial-memcall -Wno-inconsistent-missing-override)
target_include_directories(retail_shader_trial_ffdxvk PRIVATE $<TARGET_PROPERTY:core_retail_shader_cross,INTERFACE_INCLUDE_DIRECTORIES>)
target_include_directories(retail_shader_trial_ffdxvk BEFORE PRIVATE $<TARGET_PROPERTY:retail_shader_trial_dxso,INCLUDE_DIRECTORIES>)
target_sources(retail_shader_trial PRIVATE $<TARGET_OBJECTS:retail_shader_trial_ffdxvk>)
if(APPLE)
    target_link_libraries(retail_shader_trial PRIVATE ${SHADER_TRIAL_DXVK_BUILD}/src/d3d9/libdxvk_d3d9.0.dylib)
else()
    target_link_libraries(retail_shader_trial PRIVATE
        -Wl,--start-group
        ${SHADER_TRIAL_DXVK_BUILD}/src/d3d9/libdxvk_d3d9.so.0.20600.p/d3d9_options.cpp.o
        ${SHADER_TRIAL_DXVK_BUILD}/src/d3d9/libdxvk_d3d9.so.0.20600.p/d3d9_util.cpp.o
        ${SHADER_TRIAL_DXVK_BUILD}/src/dxso/libdxso.a
        ${SHADER_TRIAL_DXVK_BUILD}/src/dxvk/libdxvk.a
        ${SHADER_TRIAL_DXVK_BUILD}/src/spirv/libspirv.a
        ${SHADER_TRIAL_DXVK_BUILD}/src/vulkan/libvkcommon.a
        ${SHADER_TRIAL_DXVK_BUILD}/src/wsi/libwsi.a
        ${SHADER_TRIAL_DXVK_BUILD}/src/util/libutil.a
        ${SHADER_TRIAL_DXVK_BUILD}/subprojects/libdisplay-info/libdisplay-info.a
        -Wl,--end-group
        ${CMAKE_DL_LIBS}
    )
endif()
set_property(TARGET retail_shader_trial APPEND PROPERTY BUILD_RPATH ${SHADER_TRIAL_DXVK_BUILD}/src/d3d9)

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

add_executable(retail_shader_handwritten
    Big.cpp
    Big.h
    Compare.cpp
    Compare.h
    CoverageMetal.h
    CoverageMetal.mm
    GpuRun.h
    HandWrittenTrial.cpp
    PostTokens.h
    MetalRun.mm
    SpirvPatch.cpp
    SpirvPatch.h
    VulkanRun.cpp
    $<TARGET_OBJECTS:retail_shader_trial_dxso>
)
target_compile_features(retail_shader_handwritten PRIVATE cxx_std_20)
set_source_files_properties(MetalRun.mm CoverageMetal.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc")
target_include_directories(retail_shader_handwritten PRIVATE ${SHADER_TRIAL_VULKAN_SDK}/include)
target_link_libraries(retail_shader_handwritten PRIVATE
    core_retail_shader_cross
    "-framework Metal"
    "-framework Foundation"
    ${SHADER_TRIAL_VULKAN_SDK}/lib/libMoltenVK.dylib
    ${SHADER_TRIAL_VULKAN_SDK}/lib/libSPIRV-Tools.a
    ${SHADER_TRIAL_DXVK_BUILD}/src/d3d9/libdxvk_d3d9.0.dylib
)
set_target_properties(retail_shader_handwritten PROPERTIES BUILD_RPATH "${SHADER_TRIAL_VULKAN_SDK}/lib;${SHADER_TRIAL_DXVK_BUILD}/src/d3d9")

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
