# SPDX-FileCopyrightText: 2026 Phosphor Works Team
# SPDX-License-Identifier: GPL-3.0-or-later
#
# doomfire-stria: pure Stria port of doomfire, matching phosphorworks/doomfire
# feature-for-feature and byte-for-byte.

cmake_minimum_required(VERSION 3.16)

# Match phosphorworks/doomfire default Release optimization (-O2) unless overridden.
if(NOT DEFINED CMAKE_C_FLAGS_RELEASE)
    set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG" CACHE STRING "Flags used by the C compiler during RELEASE builds.")
endif()

project(doomfire-stria LANGUAGES C)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(STRIA "stria" CACHE FILEPATH "Path to the stria compiler executable")
if(EXISTS "${STRIA}" AND NOT IS_DIRECTORY "${STRIA}")
    get_filename_component(STRIA_EXECUTABLE "${STRIA}" ABSOLUTE)
else()
    unset(STRIA_EXECUTABLE CACHE)
    find_program(STRIA_EXECUTABLE NAMES "${STRIA}" REQUIRED)
endif()

set(STRIA_STD_DIR "$ENV{STRIA_STD_DIR}" CACHE PATH "Path to the Stria standard library directory")
set(_stria_std_dir "")
if(NOT "${STRIA_STD_DIR}" STREQUAL "")
    get_filename_component(_stria_std_dir "${STRIA_STD_DIR}" ABSOLUTE)
endif()

set(GEN_C "${CMAKE_CURRENT_BINARY_DIR}/doomfire_stria_gen.c")

set(_stria_emit_cmd "${STRIA_EXECUTABLE}" emit-c "${CMAKE_CURRENT_SOURCE_DIR}" -o "${GEN_C}")
if(NOT "${_stria_std_dir}" STREQUAL "")
    list(PREPEND _stria_emit_cmd "${CMAKE_COMMAND}" -E env "STRIA_STD_DIR=${_stria_std_dir}")
endif()

add_custom_command(
    OUTPUT "${GEN_C}"
    COMMAND ${_stria_emit_cmd}
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/stria.toml"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/main.stria"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/fire.stria"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/sys/posix.stria"
    COMMENT "Emitting C11 from Stria sources"
    VERBATIM
)

add_executable(doomfire-stria "${GEN_C}")
set_target_properties(doomfire-stria PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
target_compile_options(doomfire-stria PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_link_libraries(doomfire-stria PRIVATE m)

include(CTest)
if(BUILD_TESTING)
    add_test(
        NAME stria_fire_unit_tests
        COMMAND "${STRIA_EXECUTABLE}" test "${CMAKE_CURRENT_SOURCE_DIR}"
            --cache-dir "${CMAKE_CURRENT_BINARY_DIR}/.stria-cache"
    )
    if(NOT "${_stria_std_dir}" STREQUAL "")
        set_tests_properties(stria_fire_unit_tests PROPERTIES ENVIRONMENT "STRIA_STD_DIR=${_stria_std_dir}")
    endif()
endif()

include(GNUInstallDirs)
install(TARGETS doomfire-stria RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
