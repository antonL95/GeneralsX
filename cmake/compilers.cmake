
message(STATUS "CMAKE_CXX_COMPILER: ${CMAKE_CXX_COMPILER}")
message(STATUS "CMAKE_CXX_COMPILER_ID: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "CMAKE_CXX_COMPILER_VERSION: ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "CMAKE_INSTALL_PREFIX: ${CMAKE_INSTALL_PREFIX}")

string(APPEND CMAKE_CXX_FLAGS_RELEASE " -g")
string(APPEND CMAKE_C_FLAGS_RELEASE " -g")

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-Wsuggest-override>)
add_compile_options(-ffp-contract=off)
add_compile_options(-fno-strict-aliasing)

if(RTS_BUILD_OPTION_ASAN)
    add_compile_options(-fsanitize=address)
    add_link_options(-fsanitize=address)
endif()
