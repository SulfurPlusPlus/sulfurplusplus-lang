cmake_minimum_required(VERSION 3.16)
project(Sulfur++ LANGUAGES CXX C)

# -------------------------------------------------
# LLVM / JIT support (optional)
# -------------------------------------------------
option(USE_LLVM "Enable LLVM backend / JIT" OFF)
set(USE_LLVM OFF CACHE BOOL "Force LLVM off" FORCE)

# Force C++17
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS ON)

# -------------------------------------------------
# Find LLVM early so we can adjust compiler flags
# -------------------------------------------------
set(LLVM_LIBS "")
set(CLEAN_LLVM_INCLUDES "")

# -------------------------------------------------
# Find libcurl for HTTP client (optional)
# -------------------------------------------------
find_package(CURL QUIET)
if(CURL_FOUND)
    message(STATUS "Found libcurl: ${CURL_VERSION}")
endif()

if(USE_LLVM)

# -------------------------------------------------
# Find LLVM early so we can adjust compiler flags
# -------------------------------------------------
set(LLVM_LIBS "")
set(CLEAN_LLVM_INCLUDES "")

# -------------------------------------------------
# Compiler flags for maximum optimization
# -------------------------------------------------
if(MSVC)
    add_compile_options(/W4 /Ot /Oy /GL)
    add_compile_options(/Zc:__cplusplus /Zc:preprocessor)
else()
    add_compile_options(-Wall -Wextra -O3)
    if(NOT USE_LLVM)
        add_compile_options(-flto)
        add_link_options(-flto)
    endif()
    add_compile_definitions(_GNU_SOURCE)
endif()
endif()

# -------------------------------------------------
# Source lists
# -------------------------------------------------
set(CORE_SOURCES
    src/core/lexer.cpp
    src/core/parser.cpp
    src/core/resolver.cpp
    src/core/interpreter.cpp
    src/core/environment.cpp
    src/core/value.cpp
    src/core/gc.cpp
    src/core/semantic/type.cpp
    src/core/semantic/symbol_table.cpp
    src/core/semantic/type_checker.cpp
    src/core/semantic/analyzer.cpp
    src/core/ir/instruction.cpp
    src/core/ir/builder.cpp
    src/core/ir/ast_lower.cpp
    src/core/ir/passes.cpp
src/core/formatter.cpp
    src/core/linter.cpp
    src/core/semver.cpp
    src/tools/sulfur_toml.cpp
)

set(ALL_CORE_SOURCES ${CORE_SOURCES})

# -------------------------------------------------
# Embedded resources
# -------------------------------------------------
set(EMBEDDED_RESOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/resources/emulated/sfpp")
file(GLOB_RECURSE EMBEDDED_RESOURCE_FILES CONFIGURE_DEPENDS
     "${EMBEDDED_RESOURCE_DIR}/*")
set(GENERATED_EMBEDDED_HEADER
    "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_resources.hpp")

add_custom_command(
    OUTPUT "${GENERATED_EMBEDDED_HEADER}"
    COMMAND "${CMAKE_COMMAND}"
            "-DEMBED_SRC_DIR=${EMBEDDED_RESOURCE_DIR}"
            "-DEMBED_OUT=${GENERATED_EMBEDDED_HEADER}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_embedded.cmake"
    DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/cmake/generate_embedded.cmake"
            ${EMBEDDED_RESOURCE_FILES}
    COMMENT "Generating embedded Sulfur++ resources"
    VERBATIM
)

add_custom_target(embedded_resources
    DEPENDS "${GENERATED_EMBEDDED_HEADER}")

if(USE_LLVM)
    list(APPEND ALL_CORE_SOURCES
        src/llvm/llvm_ir_builder.cpp
        src/llvm/llvm_aot.cpp
    )
endif()

# -------------------------------------------------
# sulfur shared library (core runtime)
# -------------------------------------------------
add_library(sulfur SHARED ${ALL_CORE_SOURCES})
target_include_directories(sulfur PUBLIC include)
target_include_directories(sulfur PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
add_dependencies(sulfur embedded_resources)

if(USE_LLVM)
    target_include_directories(sulfur PUBLIC ${CLEAN_LLVM_INCLUDES})
    target_link_libraries(sulfur PUBLIC ${LLVM_LIBS})
    target_compile_definitions(sulfur PUBLIC ENABLE_LLVM)
endif()

# Link libcurl for HTTP client if available
if(CURL_FOUND)
    target_link_libraries(sulfur PUBLIC ${CURL_LIBRARIES})
    target_include_directories(sulfur PUBLIC ${CURL_INCLUDE_DIRS})
endif()

# -------------------------------------------------
# sfpp executable (Sulfur++ Interpreter)
# -------------------------------------------------
add_executable(sfpp src/tools/combust.cpp src/tools/compiler.cpp)
target_include_directories(sfpp PRIVATE include)
target_link_libraries(sfpp PRIVATE sulfur)
# `--compile` shells out to a C++ compiler and needs the headers even when the
# build directory is outside the source tree. Bake the in-tree locations in.
target_compile_definitions(sfpp PRIVATE
    SFPP_SOURCE_INCLUDE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/include"
    SFPP_SOURCE_STD_DIR="${CMAKE_CURRENT_SOURCE_DIR}/std")

# -------------------------------------------------
# sfpm executable (Package Manager)
# -------------------------------------------------
add_executable(sfpm src/tools/sfpm.cpp)
target_include_directories(sfpm PRIVATE include)
target_link_libraries(sfpm PRIVATE sulfur)

# -------------------------------------------------
# sulfur-lsp executable (Language Server Protocol)
# -------------------------------------------------
add_executable(sulfur-lsp src/tools/lsp.cpp)
target_include_directories(sulfur-lsp PRIVATE include)
target_link_libraries(sulfur-lsp PRIVATE sulfur)

# -------------------------------------------------
# sulfur-debug executable (Interactive Debugger)
# -------------------------------------------------
add_executable(sulfur-debug src/tools/debugger.cpp)
target_include_directories(sulfur-debug PRIVATE include)
target_link_libraries(sulfur-debug PRIVATE sulfur)

# -------------------------------------------------
# Relocatable runtime
#
# the executables link against libsulfur as a shared library. Bake an
# origin-relative rpath so a staged bundle (exe + library + std/ in the same
# folder) runs without LD_LIBRARY_PATH.
# -------------------------------------------------
if(APPLE)
    set(_sfpp_rpath "@loader_path")
elseif(UNIX)
    set(_sfpp_rpath "$ORIGIN")
endif()
if(DEFINED _sfpp_rpath)
    set_target_properties(sfpp sfpm sulfur-lsp sulfur-debug PROPERTIES
        BUILD_RPATH "${_sfpp_rpath}"
        INSTALL_RPATH "${_sfpp_rpath}")
endif()

# -------------------------------------------------
# Copy stdlib
# -------------------------------------------------
add_custom_command(TARGET sfpp POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${CMAKE_CURRENT_SOURCE_DIR}/src/stdlib
                $<TARGET_FILE_DIR:sfpp>/std
    COMMENT "Copying standard library (.sfpp) to build directory..."
)

# -------------------------------------------------
# Convenience targets
# -------------------------------------------------
add_custom_target(run
    COMMAND $<TARGET_FILE:sfpp>
    DEPENDS sfpp
    WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
    COMMENT "Launching Sulfur++ REPL..."
)

# -------------------------------------------------
# Automated Testing (CTest)
# -------------------------------------------------
enable_testing()

# CONFIGURE_DEPENDS makes the build system re-run this glob whenever the
# contents of tests/ change, so a newly added tests/NN_*.sfpp is picked up
# automatically (no manual re-configure) and the suite can never silently
# run a stale set of tests.
file(GLOB TEST_FILES CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/tests/*.sfpp")
list(SORT TEST_FILES)

set(_registered_test_names "")
foreach(TEST_PATH ${TEST_FILES})
    get_filename_component(TEST_NAME ${TEST_PATH} NAME_WE)
    # Test names must be unique, otherwise one script would silently shadow
    # another and the suite would quietly lose coverage.
    if(TEST_NAME IN_LIST _registered_test_names)
        message(FATAL_ERROR
            "Duplicate CTest name '${TEST_NAME}' derived from ${TEST_PATH}. "
            "Rename the script so its stem is unique.")
    endif()
    list(APPEND _registered_test_names ${TEST_NAME})
    add_test(NAME ${TEST_NAME}
             COMMAND sfpp ${TEST_PATH}
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endforeach()

list(LENGTH TEST_FILES _sfpp_test_count)
message(STATUS "Registered ${_sfpp_test_count} Sulfur++ script test(s) from tests/*.sfpp")

# ---------------------------------------------------------------------------
# Deprecation-warning guard
#
# The old stream operator (`Terminal.Out << "text" << Terminal.EOL`) is a
# WARNING (W_DEPRECATED), not an error: it still runs. The analyzer writes the
# diagnostic to stderr (see src/core/semantic/analyzer.cpp), so we merge the
# streams and match on the merged output. PASS_REGULAR_EXPRESSION makes the
# test fail whenever W_DEPRECATED is absent, independently of the script's exit
# code -- so removing the deprecation warning breaks this test.
# ---------------------------------------------------------------------------
if(WIN32)
    add_test(NAME deprecation_warning_emitted
             COMMAND cmd /C
                     "\"$<TARGET_FILE:sfpp>\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/28_old_syntax_warns.sfpp\" 2>&1"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
else()
    add_test(NAME deprecation_warning_emitted
             COMMAND sh -c
                     "\"$<TARGET_FILE:sfpp>\" \"${CMAKE_CURRENT_SOURCE_DIR}/tests/28_old_syntax_warns.sfpp\" 2>&1"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()
set_tests_properties(deprecation_warning_emitted PROPERTIES
    PASS_REGULAR_EXPRESSION "W_DEPRECATED")

# ---------------------------------------------------------------------------
# Native compilation (`sfpp --compile`)
#
# Exercises the embed-source -> g++ -> run pipeline. Requires bash and a host
# C++ compiler, so it is only registered on Unix-like hosts. The optional LLVM
# AOT backend is disabled by default and is not covered here.
# ---------------------------------------------------------------------------
if(UNIX)
    add_test(NAME native_compile_pipeline
             COMMAND bash "${CMAKE_CURRENT_SOURCE_DIR}/tests/aot_test.sh"
             WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    set_tests_properties(native_compile_pipeline PROPERTIES
        ENVIRONMENT "SFPP=$<TARGET_FILE:sfpp>"
        LABELS "native")
endif()

