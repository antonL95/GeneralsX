cmake_minimum_required(VERSION 3.28)
find_package(Git QUIET)
if(NOT Git_FOUND)
  message(FATAL_ERROR "DXVK Git discovery failed for ${source}.")
endif()

execute_process(
  COMMAND "${GIT_EXECUTABLE}" rev-parse --local-env-vars
  OUTPUT_VARIABLE local_env
  RESULT_VARIABLE result
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "DXVK Git environment discovery failed for ${source}:\n${error}")
endif()
string(REGEX MATCHALL "GIT_[A-Z0-9_]+" local_git_vars "${local_env}")
foreach(variable IN LISTS local_git_vars ITEMS
    GIT_NAMESPACE GIT_QUARANTINE_PATH GIT_DEFAULT_HASH GIT_DEFAULT_REF_FORMAT)
  unset(ENV{${variable}})
endforeach()

function(dxvk_git directory operation)
  execute_process(
    COMMAND "${GIT_EXECUTABLE}" -C "${directory}" ${ARGN}
    RESULT_VARIABLE result
    ERROR_VARIABLE error
    OUTPUT_VARIABLE output
    OUTPUT_STRIP_TRAILING_WHITESPACE
  )
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "DXVK ${operation} failed for ${revision} at ${directory}:\n${error}")
  endif()
  set(dxvk_git_output "${output}" PARENT_SCOPE)
endfunction()

execute_process(
  COMMAND "${CMAKE_COMMAND}" -E sha256sum "${patch}"
  RESULT_VARIABLE result
  ERROR_VARIABLE error
  OUTPUT_VARIABLE checksum
)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "DXVK patch hashing failed for ${patch} at ${source}:\n${error}")
endif()
string(REGEX MATCH "^[0-9a-f]+" patch_hash "${checksum}")
set(stamp_name ".dxvk-retail-stamp")
set(expected_stamp "${revision}\n${patch_hash}\n")

file(GLOB existing LIST_DIRECTORIES TRUE "${source}/*")
if(existing OR EXISTS "${source}/.git")
  set(stamp "${source}/${stamp_name}")
  if(NOT EXISTS "${source}/.git" OR NOT EXISTS "${stamp}" OR IS_SYMLINK "${stamp}")
    message(FATAL_ERROR "DXVK checkout stamp verification failed at ${source}: expected ${stamp} in a managed checkout.")
  endif()
  execute_process(
    COMMAND "${CMAKE_COMMAND}" -E cat "${stamp}"
    RESULT_VARIABLE result
    ERROR_VARIABLE error
    OUTPUT_VARIABLE actual_stamp
  )
  if(NOT result STREQUAL "0")
    message(FATAL_ERROR "DXVK checkout stamp read failed at ${stamp}:\n${error}")
  endif()
  if(NOT actual_stamp STREQUAL expected_stamp)
    message(FATAL_ERROR "DXVK checkout stamp mismatch at ${stamp}: expected revision ${revision} and patch hash ${patch_hash} for ${patch}.")
  endif()
  dxvk_git("${source}" "checkout revision verification" rev-parse --verify HEAD)
  if(NOT dxvk_git_output STREQUAL revision)
    message(FATAL_ERROR "DXVK checkout revision mismatch at ${source}: expected ${revision}, found ${dxvk_git_output}.")
  endif()
  dxvk_git("${source}" "retail effects patch verification (${patch})" apply --reverse --check --whitespace=error-all "${patch}")
  message(STATUS "Reusing stamped DXVK checkout at ${source}")
  return()
endif()

set(staged "${source}.fetching")
if(EXISTS "${staged}")
  message(FATAL_ERROR "Incomplete DXVK checkout at ${staged}. Configure in a fresh build directory.")
endif()
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${staged}"
  RESULT_VARIABLE result
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "DXVK checkout staging failed at ${staged}:\n${error}")
endif()

dxvk_git("${staged}" "initialization" init --quiet)
dxvk_git("${staged}" "remote setup" remote add origin "${repository}")
dxvk_git("${staged}" "fetch" fetch --quiet --depth=1 origin "${revision}")
dxvk_git("${staged}" "checkout" checkout --quiet --detach "${revision}")
dxvk_git("${staged}" "retail effects patch check (${patch})" apply --check --whitespace=error-all "${patch}")
dxvk_git("${staged}" "retail effects patch application (${patch})" apply --whitespace=error-all "${patch}")
dxvk_git("${staged}" "submodule checkout" submodule update --quiet --init --recursive --depth=1)
set(stamp "${staged}/${stamp_name}")
execute_process(
  COMMAND "${CMAKE_COMMAND}" -E echo_append "${expected_stamp}"
  OUTPUT_FILE "${stamp}"
  RESULT_VARIABLE result
  ERROR_VARIABLE error
)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "DXVK checkout stamp write failed at ${stamp}:\n${error}")
endif()
file(RENAME "${staged}" "${source}" RESULT result)
if(NOT result STREQUAL "0")
  message(FATAL_ERROR "DXVK checkout publication failed from ${staged} to ${source}: ${result}")
endif()
