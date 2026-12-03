# SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
#
# SPDX-License-Identifier: GPL-3.0-or-later

# Host build of the game-independent core and the other suites: cmake --workflow --preset tests
cmake_minimum_required(VERSION 3.25)
project(BottomlessChestTests LANGUAGES CXX)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

find_package(nlohmann_json CONFIG REQUIRED)
find_package(Catch2 3 CONFIG REQUIRED)
find_program(NODE node REQUIRED)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../src/core/*.cpp")

add_executable(core_tests ${TEST_SOURCES} ${CORE_SOURCES})
target_compile_features(core_tests PRIVATE cxx_std_23)
target_include_directories(core_tests PRIVATE ../src)
target_compile_definitions(core_tests PRIVATE BC_REPO_ROOT="${REPO_ROOT}" CATCH_CONFIG_ENABLE_OPTIONAL_STRINGMAKER CATCH_CONFIG_ENABLE_PAIR_STRINGMAKER CATCH_CONFIG_ENABLE_TUPLE_STRINGMAKER)
target_compile_options(core_tests PRIVATE -Wall -Wextra -Werror)
target_link_libraries(core_tests PRIVATE nlohmann_json::nlohmann_json Catch2::Catch2WithMain)

include(CTest)
include(Catch)
catch_discover_tests(core_tests TEST_PREFIX "core: ")

add_test(NAME ui COMMAND "${NODE}" --test --test-timeout=10000 "${REPO_ROOT}/tests/ui/")
add_test(NAME presets-generated COMMAND Python3::Interpreter "${REPO_ROOT}/tools/gen-presets.py" --check)
