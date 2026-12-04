set(RETAIL_SHADER_SRC
    Include/RetailShader/Bytecode.h
    Include/RetailShader/Cache.h
    Include/RetailShader/Translator.h
    Source/Bytecode.cpp
    Source/Cache.cpp
    Source/Emitter.cpp
)

add_library(core_retail_shader STATIC)
set_target_properties(core_retail_shader PROPERTIES OUTPUT_NAME retail_shader)
target_sources(core_retail_shader PRIVATE ${RETAIL_SHADER_SRC})
target_compile_features(core_retail_shader PUBLIC cxx_std_20)
target_include_directories(core_retail_shader PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/Include)
