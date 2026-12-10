add_subdirectory(Dependencies)
add_subdirectory(Core)
add_subdirectory(Render)

if(RTS_BUILD_ZEROHOUR)
    add_subdirectory(Lua)
    add_executable(z_googletest)
    target_link_libraries(z_googletest PRIVATE
        corei_googletest
        z_gameenginedevice
        zi_always
    )
    if(NOT WIN32)
        set(z_test_engine_dir "${PROJECT_SOURCE_DIR}/GeneralsMD/Code")
        set(z_test_scripts_dir "${z_test_engine_dir}/GameEngine/Source/GameLogic/ScriptEngine")
        find_package(EXPAT REQUIRED)
        target_sources(z_googletest PRIVATE
            "${z_test_engine_dir}/Main/LinuxStubs.cpp"
            "${z_test_engine_dir}/GameEngine/Source/GameClient/ClientLuaEvents.cpp"
            "${z_test_scripts_dir}/LuaEventTables.cpp"
            "${z_test_scripts_dir}/LuaLogicBindings.cpp"
            "${z_test_scripts_dir}/LuaScriptEngine.cpp"
            "${z_test_scripts_dir}/LuaState.cpp"
        )
        target_link_libraries(z_googletest PRIVATE EXPAT::EXPAT z_lua z_gameengine z_gameenginedevice)
        find_program(GENERALSX_TEST_GLSLANG_VALIDATOR glslangValidator REQUIRED)
        set(z_test_glsl_compiler "${CMAKE_CURRENT_SOURCE_DIR}/Render/TestGlslCompiler.cpp")
        target_sources(z_googletest PRIVATE "${z_test_glsl_compiler}")
        set_property(SOURCE "${z_test_glsl_compiler}" APPEND PROPERTY COMPILE_DEFINITIONS
            "GENERALSX_TEST_GLSLANG_VALIDATOR=\"${GENERALSX_TEST_GLSLANG_VALIDATOR}\"")
    endif()
    add_test(NAME z_googletest COMMAND z_googletest)
endif()
