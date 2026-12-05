set(MINIDUMPER_SRC
    "Include/MiniDumper/MiniDumper.h"
    "MiniDumper.cpp"
)

add_library(core_minidumper STATIC)

target_sources(core_minidumper PRIVATE ${MINIDUMPER_SRC})

target_include_directories(core_minidumper PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

target_link_libraries(core_minidumper PUBLIC
    core_libraries
    deps_dbghelp
)

target_link_libraries(core_minidumper PRIVATE
    core_config
    deps_utility
    resources
)
