cmake_minimum_required(VERSION 3.20)
project(libriichi VERSION 0.1.0 LANGUAGES CXX)

set(LIBRIICHI_PACKAGE_VERSION "0.1.0" CACHE STRING "PEP 440 package version")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(LIBRIICHI_BUILD_TESTS "Build C++ unit tests" ON)
option(LIBRIICHI_BUILD_PYTHON "Build Python extension module" ON)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(LIBRIICHI_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(LIBRIICHI_DATA_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/data/agari.bin.gz"
    "${CMAKE_CURRENT_SOURCE_DIR}/data/shanten_jihai.bin.gz"
    "${CMAKE_CURRENT_SOURCE_DIR}/data/shanten_suhai.bin.gz"
)

add_custom_command(
    OUTPUT
        "${LIBRIICHI_GENERATED_DIR}/embedded_tables.hpp"
        "${LIBRIICHI_GENERATED_DIR}/embedded_tables.cpp"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_data.py"
            embed "${CMAKE_CURRENT_SOURCE_DIR}/data" "${LIBRIICHI_GENERATED_DIR}"
    DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_data.py"
        ${LIBRIICHI_DATA_FILES}
    COMMENT "Generating embedded lookup table sources"
    VERBATIM
)

add_library(riichi_core STATIC
    cpp/src/tile.cpp
    cpp/src/hand.cpp
    cpp/src/json.cpp
    cpp/src/algo/point.cpp
    cpp/src/algo/shanten.cpp
    cpp/src/algo/agari.cpp
    cpp/src/algo/sp.cpp
    cpp/src/mjai/event.cpp
    cpp/src/state/player_state.cpp
    cpp/src/state/obs_encoder.cpp
)

target_include_directories(riichi_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/cpp/include"
)

if(MSVC)
    target_compile_options(riichi_core PRIVATE /W4 /utf-8 $<$<NOT:$<CONFIG:Debug>>:/O2>)
else()
    target_compile_options(riichi_core PRIVATE -Wall -Wextra -Wpedantic $<$<NOT:$<CONFIG:Debug>>:-O3>)
endif()

if(LIBRIICHI_BUILD_PYTHON)
    find_package(Python3 COMPONENTS Interpreter Development.Module REQUIRED)

    Python3_add_library(_core MODULE WITH_SOABI
        cpp/src/bindings/py_module.cpp
        "${LIBRIICHI_GENERATED_DIR}/embedded_tables.cpp"
    )
    target_link_libraries(_core PRIVATE riichi_core)
    target_include_directories(_core PRIVATE "${LIBRIICHI_GENERATED_DIR}")
    target_compile_definitions(_core PRIVATE
        LIBRIICHI_VERSION="${LIBRIICHI_PACKAGE_VERSION}"
        LIBRIICHI_PROFILE="$<IF:$<CONFIG:Debug>,debug,release>"
    )
    if(MSVC)
        target_compile_options(_core PRIVATE /W4 /utf-8 $<$<NOT:$<CONFIG:Debug>>:/O2>)
    else()
        target_compile_options(_core PRIVATE -Wall -Wextra -Wpedantic $<$<NOT:$<CONFIG:Debug>>:-O3>)
    endif()

    install(TARGETS _core LIBRARY DESTINATION libriichi)
    install(
        FILES
            python/libriichi/__init__.py
            python/libriichi/__init__.pyi
            python/libriichi/py.typed
        DESTINATION libriichi
    )
endif()

if(LIBRIICHI_BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/cpp/tests/test_core.cpp")
    enable_testing()
    set(LIBRIICHI_TEST_DATA_DIR "${CMAKE_CURRENT_BINARY_DIR}/test_data")
    add_custom_command(
        OUTPUT
            "${LIBRIICHI_TEST_DATA_DIR}/agari.bin"
            "${LIBRIICHI_TEST_DATA_DIR}/shanten_jihai.bin"
            "${LIBRIICHI_TEST_DATA_DIR}/shanten_suhai.bin"
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_data.py"
                decompress "${CMAKE_CURRENT_SOURCE_DIR}/data" "${LIBRIICHI_TEST_DATA_DIR}"
        DEPENDS
            "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_data.py"
            ${LIBRIICHI_DATA_FILES}
        COMMENT "Decompressing lookup tables for standalone C++ tests"
        VERBATIM
    )
    add_custom_target(riichi_test_data DEPENDS
        "${LIBRIICHI_TEST_DATA_DIR}/agari.bin"
        "${LIBRIICHI_TEST_DATA_DIR}/shanten_jihai.bin"
        "${LIBRIICHI_TEST_DATA_DIR}/shanten_suhai.bin"
    )

    add_executable(riichi_tests cpp/tests/test_core.cpp)
    add_dependencies(riichi_tests riichi_test_data)
    target_link_libraries(riichi_tests PRIVATE riichi_core)
    target_compile_definitions(riichi_tests PRIVATE
        LIBRIICHI_TEST_DATA_DIR="${LIBRIICHI_TEST_DATA_DIR}"
    )
    if(MSVC)
        target_compile_options(riichi_tests PRIVATE /W4 /utf-8)
    else()
        target_compile_options(riichi_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    add_test(NAME riichi_tests COMMAND riichi_tests)
endif()
