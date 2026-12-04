set(render_dir ${PROJECT_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)
add_executable(z_render_test
    FrameMathTest.cpp
    RenderMemoryPoolsTest.cpp
    ${render_dir}/FrameMath.cpp
    ${render_dir}/Backend/RenderMemoryPools.cpp
)
target_include_directories(z_render_test PRIVATE ${render_dir})
target_link_libraries(z_render_test PRIVATE GTest::gtest_main)
if(APPLE)
    target_sources(z_render_test PRIVATE RenderDeviceTest.cpp ${render_dir}/RenderDevice.cpp)
    target_compile_definitions(z_render_test PRIVATE GENERALSX_RENDER_METAL)
    target_link_libraries(z_render_test PRIVATE core_render_metal)
elseif(TARGET core_render_vulkan)
    target_sources(z_render_test PRIVATE RenderDeviceTest.cpp ${render_dir}/RenderDevice.cpp)
    target_compile_definitions(z_render_test PRIVATE GENERALSX_RENDER_VULKAN RENDER_TEST_BACKEND=Vulkan
        RENDER_TEST_BACKEND_NAME="vulkan")
    target_link_libraries(z_render_test PRIVATE core_render_vulkan)
endif()
add_test(NAME z_render_test COMMAND z_render_test)
