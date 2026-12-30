# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)
project(sudoku-ser VERSION 1.0.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
include(GNUInstallDirs)
include(CTest)

# Zig ships its archiver as a subcommand. CMake may not find a standalone ar.
if(NOT CMAKE_AR AND CMAKE_C_COMPILER MATCHES "(^|/)zig([.]exe)?$")
    set(CMAKE_C_ARCHIVE_CREATE "\"${CMAKE_C_COMPILER}\" ar rcs <TARGET> <OBJECTS>")
    set(CMAKE_C_ARCHIVE_APPEND "${CMAKE_C_ARCHIVE_CREATE}")
    set(CMAKE_C_ARCHIVE_FINISH "")
endif()

add_library(serate_lib serate.c)
if(BUILD_SHARED_LIBS)
    target_compile_definitions(serate_lib PRIVATE SERATE_BUILD)
endif()
target_include_directories(serate_lib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

if(SKBUILD)
    # ctypes loads this shared library from the installed Python package.
    set_target_properties(serate_lib PROPERTIES OUTPUT_NAME _serate PREFIX "")
    install(TARGETS serate_lib LIBRARY DESTINATION serate RUNTIME DESTINATION serate)
    return()
endif()

add_executable(serate main.c)
target_link_libraries(serate PRIVATE serate_lib)

if(BUILD_TESTING)
    add_executable(serate_tests tests/native.c)
    add_test(NAME ratings COMMAND serate_tests)
    set_tests_properties(ratings PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME command_line COMMAND "${Python3_EXECUTABLE}"
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py" $<TARGET_FILE:serate>)
    endif()
endif()

install(TARGETS serate serate_lib)
install(FILES serate.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
install(FILES LICENSE DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/${PROJECT_NAME}")
