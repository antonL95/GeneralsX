set(SHADER_TRIAL_VULKAN_SDK "$ENV{HOME}/VulkanSDK/1.4.363.0/macOS" CACHE PATH "Vulkan SDK used by the shader trial")

add_executable(retail_shader_trial
    Capture.cpp
    Capture.h
    Compare.cpp
    Compare.h
    Dxso.cpp
    Dxso.h
    GpuRun.h
    Main.cpp
    MetalRun.mm
    Reference.cpp
    Reference.h
    Sm.cpp
    Sm.h
    Spirv.cpp
    Spirv.h
    Translate.cpp
    Translate.h
    VulkanRun.cpp
    Ways.cpp
    Ways.h
)

target_compile_features(retail_shader_trial PRIVATE cxx_std_20)
set_source_files_properties(MetalRun.mm PROPERTIES LANGUAGE CXX COMPILE_OPTIONS "-xobjective-c++;-fobjc-arc")
target_include_directories(retail_shader_trial PRIVATE ${SHADER_TRIAL_VULKAN_SDK}/include)
target_link_libraries(retail_shader_trial PRIVATE
    "-framework Metal"
    "-framework Foundation"
    ${SHADER_TRIAL_VULKAN_SDK}/lib/libshaderc_combined.a
    ${SHADER_TRIAL_VULKAN_SDK}/lib/libMoltenVK.dylib
)
set_target_properties(retail_shader_trial PROPERTIES BUILD_RPATH ${SHADER_TRIAL_VULKAN_SDK}/lib)
