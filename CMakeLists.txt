cmake_minimum_required(VERSION 3.16)
project(spdxc VERSION 0.4.0 LANGUAGES C CXX)

add_library(spdxc src/alloc.c src/error.c src/expr.c src/parse.c
    src/policy.c src/simplify.c src/metadata.c src/table_lookup.c
    src/tables.c src/easy.c)
target_include_directories(spdxc PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>)
target_compile_features(spdxc PUBLIC c_std_99)
if(MSVC)
    target_compile_options(spdxc PRIVATE /W4 /WX)
else()
    target_compile_options(spdxc PRIVATE -Wall -Wextra -Werror)
endif()
if(MSVC)
    # strerror/printf are ISO C; MSVC deprecates some CRT calls as C4996.
    target_compile_definitions(spdxc PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

include(GNUInstallDirs)
install(TARGETS spdxc
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

option(SPDXC_BUILD_EXAMPLES "Build spdxc examples" ON)

if(SPDXC_BUILD_EXAMPLES)
    add_executable(spdxc-check examples/spdxc-check.c)
    target_link_libraries(spdxc-check PRIVATE spdxc)
    if(MSVC)
        target_compile_options(spdxc-check PRIVATE /W4 /WX)
    else()
        target_compile_options(spdxc-check PRIVATE -Wall -Wextra -Werror)
    endif()
    if(MSVC)
        target_compile_definitions(spdxc-check PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
endif()

option(SPDXC_BUILD_TESTS "Build spdxc tests" ON)

if(SPDXC_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.14.0.zip
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    # For Windows: prevent overriding the parent project's compiler/linker settings.
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)

    enable_testing()

    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)

    add_executable(spdxc_tests
        tests/test_parse.cxx
        tests/test_policy.cxx
        tests/test_simplify.cxx
        tests/test_tables.cxx
        tests/test_metadata.cxx
        tests/test_easy.cxx
    )
    target_link_libraries(spdxc_tests PRIVATE spdxc GTest::gtest_main)
    target_compile_definitions(spdxc_tests PRIVATE
        SPDXC_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tools/data")
    if(MSVC)
        target_compile_options(spdxc_tests PRIVATE /W4 /WX)
    else()
        target_compile_options(spdxc_tests PRIVATE -Wall -Wextra -Werror)
    endif()
    if(MSVC)
        target_compile_definitions(spdxc_tests PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()

    include(GoogleTest)
    gtest_discover_tests(spdxc_tests)

    # spdxc-check output: metadata lines and property-policy flags.
    add_test(NAME check_metadata_output
        COMMAND spdxc-check "MIT OR JSON AND GPL-2.0")
    set_tests_properties(check_metadata_output PROPERTIES
        PASS_REGULAR_EXPRESSION
            "license: MIT - MIT License \\[OSI-approved\\] \\[FSF libre\\];license: JSON - JSON License \\[not OSI-approved\\] \\[FSF not libre\\];license: GPL-2.0 - GNU General Public License v2.0 only \\[OSI-approved\\] \\[FSF libre\\] \\[deprecated\\]")
    add_test(NAME check_allow_osi_satisfies
        COMMAND spdxc-check --allow-osi "MIT OR JSON")
    set_tests_properties(check_allow_osi_satisfies PROPERTIES
        PASS_REGULAR_EXPRESSION "policy: SATISFIES")
    # FSF-UNKNOWN must not match an --allow-fsf rule: 0BSD is
    # OSI-approved but FSF-unevaluated, so it violates (exit 3).
    # NOTE: WILL_FAIL alone, no PASS_REGULAR_EXPRESSION — in this
    # CMake version a matching required regex overrides the exit code
    # for the pass decision, and WILL_FAIL then inverts that into a
    # failure, so the exit code is the assertion here. The VIOLATES
    # output text is covered by the API tests and the manual demo.
    add_test(NAME check_allow_fsf_unknown_fails
        COMMAND spdxc-check --allow-fsf 0BSD)
    set_tests_properties(check_allow_fsf_unknown_fails PROPERTIES
        WILL_FAIL TRUE)

    # Corpus replay: the same seeds the libFuzzer targets use, run as an
    # ordinary test on every platform. The file list is enumerated at
    # configure time and passed as arguments, so the runner needs no
    # directory listing (plain ISO C99, MSVC-safe).
    add_executable(spdxc_corpus_replay fuzz/corpus_replay.c)
    target_link_libraries(spdxc_corpus_replay PRIVATE spdxc)
    if(MSVC)
        target_compile_options(spdxc_corpus_replay PRIVATE /W4 /WX)
    else()
        target_compile_options(spdxc_corpus_replay PRIVATE -Wall -Wextra -Werror)
    endif()
    if(MSVC)
        target_compile_definitions(spdxc_corpus_replay PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()

    file(GLOB PARSE_CORPUS_FILES LIST_DIRECTORIES false
        "${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus/parse/*")
    file(GLOB SIMPLIFY_CORPUS_FILES LIST_DIRECTORIES false
        "${CMAKE_CURRENT_SOURCE_DIR}/fuzz/corpus/simplify/*")
    add_test(NAME corpus_replay_parse
        COMMAND spdxc_corpus_replay parse ${PARSE_CORPUS_FILES})
    add_test(NAME corpus_replay_simplify
        COMMAND spdxc_corpus_replay simplify ${SIMPLIFY_CORPUS_FILES})
endif()

option(SPDXC_FUZZING "Build libFuzzer targets (clang with libFuzzer only)" OFF)

if(SPDXC_FUZZING)
    # Apple Clang ships no libFuzzer, MSVC has none, and GCC has none:
    # a live fuzzer is only practical on Linux CI with clang.
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "Clang")
        message(FATAL_ERROR "SPDXC_FUZZING requires clang with libFuzzer")
    endif()

    # Instrument the library itself: the fuzzer needs ASan and coverage
    # instrumentation of the code under test, and every consumer of the
    # static library links the ASan runtime (without the fuzzer main,
    # so tests and examples still link when built in fuzzing mode).
    target_compile_options(spdxc PRIVATE -fsanitize=fuzzer,address)
    target_link_options(spdxc INTERFACE -fsanitize=address)

    foreach(target IN ITEMS fuzz_parse fuzz_simplify)
        add_executable(${target} fuzz/${target}.c)
        target_link_libraries(${target} PRIVATE spdxc)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Werror
            -fsanitize=fuzzer,address)
        target_link_options(${target} PRIVATE -fsanitize=fuzzer,address)
    endforeach()
endif()
