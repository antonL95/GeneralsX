if(APPLE)
    set(render_dir ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)
    add_executable(z_render_test
        RenderDeviceTest.cpp
        ${render_dir}/RenderDevice.cpp
    )
    target_include_directories(z_render_test PRIVATE ${render_dir})
    target_compile_definitions(z_render_test PRIVATE GENERALSX_RENDER_METAL)
    target_link_libraries(z_render_test PRIVATE core_render_metal GTest::gtest_main)
    add_test(NAME z_render_test COMMAND z_render_test)
endif()
