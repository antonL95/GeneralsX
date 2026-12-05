set(RETAIL_SHADER_SRC
    Include/RetailShader/Bytecode.h
    Include/RetailShader/Cache.h
    Include/RetailShader/EffectState.h
    Include/RetailShader/FixedDraw.h
    Include/RetailShader/FixedFunction.h
    Include/RetailShader/Glsl.h
    Include/RetailShader/HandWritten.h
    Include/RetailShader/Msl.h
    Include/RetailShader/ShaderLibrary.h
    Include/RetailShader/SpirvBuilder.h
    Include/RetailShader/SpirvWriter.h
    Include/RetailShader/Translator.h
    Source/Analysis.cpp
    Source/Analysis.h
    Source/Bytecode.cpp
    Source/Cache.cpp
    Source/EffectState.cpp
    Source/FixedDraw.cpp
    Source/FixedFunction.cpp
    Source/FixedSpirv.cpp
    Source/GlslCommon.cpp
    Source/HandWritten.cpp
    Source/HandWrittenSpirv.h
    Source/MslContract.cpp
    Source/ShaderLibrary.cpp
    Source/SpirvBuilder.cpp
    Source/SpirvWriter.cpp
    Source/SpirvWriterBase.h
    Source/Emitter.cpp
)

set(RETAIL_SHADER_CROSS_SRC
    Include/RetailShader/Spirv.h
    Source/Cross/MslFromSpirv.cpp
    Source/Cross/SpirvFromGlsl.cpp
)

add_library(core_retail_shader STATIC)
set_target_properties(core_retail_shader PROPERTIES OUTPUT_NAME retail_shader)
target_sources(core_retail_shader PRIVATE ${RETAIL_SHADER_SRC})
target_compile_features(core_retail_shader PUBLIC cxx_std_20)
target_include_directories(core_retail_shader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Include)

find_package(glslang CONFIG REQUIRED)
find_package(spirv_cross_core CONFIG REQUIRED)
find_package(spirv_cross_glsl CONFIG REQUIRED)
find_package(spirv_cross_msl CONFIG REQUIRED)

add_library(core_retail_shader_cross STATIC)
set_target_properties(core_retail_shader_cross PROPERTIES OUTPUT_NAME retail_shader_cross NO_SYSTEM_FROM_IMPORTED ON)
target_sources(core_retail_shader_cross PRIVATE ${RETAIL_SHADER_CROSS_SRC})
target_link_libraries(core_retail_shader_cross PUBLIC core_retail_shader PRIVATE glslang::glslang glslang::SPIRV
    glslang::glslang-default-resource-limits spirv-cross-msl spirv-cross-core)
target_compile_definitions(core_retail_shader_cross INTERFACE RETAIL_SHADER_HAS_SPIRV=1)
