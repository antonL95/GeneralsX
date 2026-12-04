set(RETAIL_SHADER_SRC
    Include/RetailShader/Bytecode.h
    Include/RetailShader/Cache.h
    Include/RetailShader/EffectState.h
    Include/RetailShader/Msl.h
    Include/RetailShader/Spirv.h
    Include/RetailShader/Translator.h
    Source/Bytecode.cpp
    Source/Cache.cpp
    Source/EffectState.cpp
    Source/Cross/MslFromSpirv.cpp
    Source/Cross/SpirvFromGlsl.cpp
    Source/Emitter.cpp
)

find_package(glslang CONFIG REQUIRED)
find_package(spirv_cross_core CONFIG REQUIRED)
find_package(spirv_cross_glsl CONFIG REQUIRED)
find_package(spirv_cross_msl CONFIG REQUIRED)

add_library(core_retail_shader STATIC)
set_target_properties(core_retail_shader PROPERTIES OUTPUT_NAME retail_shader NO_SYSTEM_FROM_IMPORTED ON)
target_sources(core_retail_shader PRIVATE ${RETAIL_SHADER_SRC})
target_compile_features(core_retail_shader PUBLIC cxx_std_20)
target_include_directories(core_retail_shader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Include)
target_link_libraries(core_retail_shader PRIVATE glslang::glslang glslang::SPIRV glslang::glslang-default-resource-limits spirv-cross-msl spirv-cross-core)
