# On 64-bit Windows, macOS, and Linux: use our d3dx8 implementation (GLI/GLM for math helpers)
# GeneralsX @build BenderAI 24/02/2026 Phase 5 - Skip d3dx8 on macOS/Linux due to GLI/GLM ambiguity
# GeneralsX @build felipebraz 20/06/2025 - Also build d3dx8 STATIC on macOS (D3DX math/texture stubs required for link)
# GeneralsX @bugfix felipebraz 02/03/2026 - Build real d3dx8 STATIC on Linux too (D3DXGetFVFVertexSize / D3DXLoadSurfaceFromSurface required for link)
# d3dx8 is a math/texture helper stub; core game code doesn't require it
if(APPLE OR (UNIX AND NOT APPLE))
list(APPEND SOURCE_D3DX_COMPAT
    d3dx8_compat.cpp
    d3dx8math.cpp
)

list(TRANSFORM SOURCE_D3DX_COMPAT PREPEND "Source/")

add_library(d3dx8 STATIC ${SOURCE_D3DX_COMPAT})

# GLI requires GLM_ENABLE_EXPERIMENTAL for internal extensions (like gli/core/coord.hpp)
target_compile_definitions(d3dx8 PRIVATE GLM_ENABLE_EXPERIMENTAL)

# TheSuperHackers @build 09/02/2025 Bender
# Use vcpkg find_package (like fighter19) instead of FetchContent
# This ensures compatible GLM/GLI versions via vcpkg baseline
if(NOT SAGE_USE_GLM)
    message(FATAL_ERROR "GLM is required for d3dx8 compatibility layer")
endif()

find_package(glm CONFIG REQUIRED)
target_link_libraries(d3dx8 PUBLIC glm::glm)

# GeneralsX @build felipebraz 20/06/2025 GLI causes make_vec4 ambiguity with Apple Clang - only link on Windows
if(NOT APPLE)
    find_package(gli CONFIG REQUIRED)
    target_link_libraries(d3dx8 PUBLIC gli)
endif()

# d3dx8 needs bittype.h from WWLib for Win32 types (DWORD, BYTE, UINT, etc.)
# Add only WWLib directory (not full core_wwcommon to avoid d3d8.h conflicts from WWAudio)
target_include_directories(d3dx8 PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
    ${CMAKE_SOURCE_DIR}/Core/Libraries/Source/WWVegas/WWLib
)

if(SAGE_USE_DETERMINISTIC_MATH)
    target_link_libraries(d3dx8 PUBLIC gamemath)
endif()

# Link d3dx8 to d3d8lib to get DirectX8 headers (min-dx8-sdk or DXVK)
target_link_libraries(d3dx8 PUBLIC d3d8lib)

elseif(UNIX)
# Unix only: Create empty d3dx8 stub library to satisfy d3d8lib linkage.
# Win32 uses the native d3dx8 library supplied by min-dx8-sdk.
add_library(d3dx8 INTERFACE)
target_link_libraries(d3dx8 INTERFACE d3d8lib)
endif()

if(NOT dxvk_SOURCE_DIR)
    message(FATAL_ERROR "DXVK not fetched! Ensure cmake/dx8.cmake was included")
endif()
if(APPLE OR DXVK_LINUX_SOURCE)
    target_include_directories(d3d8lib INTERFACE
        ${dxvk_SOURCE_DIR}/include/native
        ${dxvk_SOURCE_DIR}/include/native/windows
        ${dxvk_SOURCE_DIR}/include/native/directx
        ${dxvk_SOURCE_DIR}/include/vulkan
    )
else()
    target_include_directories(d3d8lib INTERFACE
        ${dxvk_SOURCE_DIR}/include/dxvk
    )
endif()
if(NOT APPLE AND NOT DXVK_LINUX_SOURCE)
    target_link_directories(d3d8lib INTERFACE
        ${dxvk_SOURCE_DIR}/lib
    )
endif()

if (UNIX)
set(SOURCE_COMPAT
    fixed_clock_compat.cpp
    module_compat.cpp
    string_compat.cpp
    thread_compat.cpp
    time_compat.cpp
    wchar_compat.cpp
    wnd_compat.cpp
)

list(TRANSFORM SOURCE_COMPAT PREPEND "Source/")

add_library(CompatLib STATIC ${SOURCE_COMPAT})

# GeneralsX @build BenderAI 24/02/2026 Phase 5 - Require C++17 for std::filesystem in compat headers
set_property(TARGET CompatLib PROPERTY CXX_STANDARD 17)
set_property(TARGET d3dx8 PROPERTY CXX_STANDARD 17)

# GeneralsX @bugfix BenderAI 02/03/2026 - Enforce DXVK source availability before CompatLib compiles
# On macOS, DXVK is built via ExternalProject (Meson) which clones the source during the BUILD phase,
# not during configure. This means _deps/dxvk-src/include/native/windows/windows_base.h does not
# exist when d3dx8 or CompatLib start compiling unless we declare an explicit ordering dependency.
# On Linux, DXVK is a pre-built tarball fetched via FetchContent (available since configure), so
# no ordering dependency is needed there.
if(APPLE AND TARGET dxvk_macos_build)
    add_dependencies(d3dx8 dxvk_macos_build)
    add_dependencies(CompatLib dxvk_macos_build)
endif()

target_include_directories(CompatLib PUBLIC 
    ${CMAKE_CURRENT_SOURCE_DIR}/Include
)

# GeneralsX @build BenderAI 10/02/2026
# Fighter19 pattern: d3d8lib (INTERFACE) links TO CompatLib
# This makes CompatLib includes transitively available to all targets linking d3d8lib
# REVERSED from previous (CompatLib linking TO d3d8lib)
target_link_libraries(d3d8lib INTERFACE CompatLib)

# CompatLib needs d3dx8 for D3DX types
# SDL3 headers available via vcpkg but linking happens in GameEngineDevice/Main
target_link_libraries(CompatLib PUBLIC d3dx8)

endif()
