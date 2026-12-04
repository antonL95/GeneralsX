set(RETAIL_FX_DIR ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WW3D2)

add_executable(retail_shader_trial
    Big.cpp
    Big.h
    Census.cpp
    Census.h
    Effects.cpp
    Effects.h
    Main.cpp
    Sm.cpp
    Sm.h
    ${RETAIL_FX_DIR}/retailfx.cpp
    ${RETAIL_FX_DIR}/retailfxprogram.cpp
)

target_compile_features(retail_shader_trial PRIVATE cxx_std_20)
target_include_directories(retail_shader_trial PRIVATE ${RETAIL_FX_DIR})
