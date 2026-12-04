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
    add_test(NAME z_googletest COMMAND z_googletest)
endif()
