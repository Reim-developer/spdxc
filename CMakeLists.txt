cmake_minimum_required(VERSION 3.16)
project(spdxc VERSION 0.2.0 LANGUAGES C CXX)

add_library(spdxc src/alloc.c src/error.c src/expr.c src/parse.c
    src/policy.c src/simplify.c src/table_lookup.c src/tables.c)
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
endif()
