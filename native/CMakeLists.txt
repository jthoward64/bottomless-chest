# SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)

project(
	BottomlessChest
	VERSION 0.1.0
	LANGUAGES CXX
)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(COMMONLIB_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/CommonLibSSE-NG")
add_subdirectory("${COMMONLIB_DIR}" CommonLibSSE SYSTEM)
include("${COMMONLIB_DIR}/cmake/CommonLibSSE.cmake")

find_package(nlohmann_json REQUIRED CONFIG)

file(GLOB_RECURSE PLUGIN_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp")

add_commonlibsse_plugin(
	"${PROJECT_NAME}"
	AUTHOR "Tag Howard"
	SOURCES ${PLUGIN_SOURCES}
)

target_compile_features("${PROJECT_NAME}" PRIVATE cxx_std_23)
target_compile_definitions("${PROJECT_NAME}" PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)

target_include_directories(
	"${PROJECT_NAME}"
	PRIVATE
		"${CMAKE_CURRENT_SOURCE_DIR}/src"
		"${CMAKE_CURRENT_SOURCE_DIR}/external/prisma"
)

target_link_libraries("${PROJECT_NAME}" PRIVATE nlohmann_json::nlohmann_json)

target_precompile_headers("${PROJECT_NAME}" PRIVATE src/PCH.h)

target_compile_options(
	"${PROJECT_NAME}"
	PRIVATE
		/utf-8
		/W4
		/permissive-
		/Zc:inline
)

target_link_options(
	"${PROJECT_NAME}"
	PRIVATE
		/OPT:REF
		/OPT:ICF
)
