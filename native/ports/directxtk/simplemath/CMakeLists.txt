# SPDX-FileCopyrightText: 2026 Tag Howard <tag@jthoward.dev>
#
# SPDX-License-Identifier: GPL-3.0-or-later

cmake_minimum_required(VERSION 3.25)
project(directxtk LANGUAGES CXX)

find_package(directxmath CONFIG REQUIRED)

add_library(DirectXTK STATIC ../Src/SimpleMath.cpp)
target_compile_features(DirectXTK PUBLIC cxx_std_17)
target_compile_definitions(DirectXTK PRIVATE _WIN32_WINNT=0x0A00)
target_include_directories(
	DirectXTK
	PUBLIC
		"$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../Inc>"
		"$<INSTALL_INTERFACE:include/directxtk>"
	PRIVATE
		../Src
)
# wrl.h, from the toolchain's xwin splat
target_include_directories(DirectXTK SYSTEM PRIVATE "${XWIN}/sdk/include/winrt")
target_link_libraries(DirectXTK PUBLIC Microsoft::DirectXMath)

install(TARGETS DirectXTK EXPORT directxtk-targets ARCHIVE DESTINATION lib)
install(FILES ../Inc/SimpleMath.h ../Inc/SimpleMath.inl DESTINATION include/directxtk)
install(EXPORT directxtk-targets NAMESPACE Microsoft:: DESTINATION share/directxtk)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/directxtk-config.cmake"
	"include(CMakeFindDependencyMacro)\nfind_dependency(directxmath CONFIG)\ninclude(\"\${CMAKE_CURRENT_LIST_DIR}/directxtk-targets.cmake\")\n")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/directxtk-config.cmake" DESTINATION share/directxtk)
