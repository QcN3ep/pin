cmake_minimum_required(VERSION 3.30)

project(pin
    VERSION 0.1.0
    DESCRIPTION "Header-only C++26 module lifecycle library"
    LANGUAGES CXX)

include(GNUInstallDirs)

add_library(pin INTERFACE)
add_library(pin::pin ALIAS pin)

target_include_directories(pin INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_compile_features(pin INTERFACE cxx_std_26)
target_compile_options(pin INTERFACE
    $<$<COMPILE_LANG_AND_ID:CXX,GNU>:-freflection>)

option(PIN_INSTALL "Install Pin and generate a CMake package" ${PROJECT_IS_TOP_LEVEL})

if(PIN_INSTALL)
    include(CMakePackageConfigHelpers)

    install(TARGETS pin
        EXPORT pinTargets)
    install(DIRECTORY include/
        DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
    install(FILES LICENSE
        DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/pin)

    set(PIN_INSTALL_CMAKEDIR ${CMAKE_INSTALL_LIBDIR}/cmake/pin)

    configure_package_config_file(
        cmake/pinConfig.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/pinConfig.cmake
        INSTALL_DESTINATION ${PIN_INSTALL_CMAKEDIR})
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/pinConfigVersion.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY SameMajorVersion
        ARCH_INDEPENDENT)

    install(EXPORT pinTargets
        FILE pinTargets.cmake
        NAMESPACE pin::
        DESTINATION ${PIN_INSTALL_CMAKEDIR})
    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/pinConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/pinConfigVersion.cmake
        DESTINATION ${PIN_INSTALL_CMAKEDIR})
endif()

if(PIN_SANITIZE)
    add_compile_options(-fsanitize=${PIN_SANITIZE} -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=${PIN_SANITIZE})
endif()

option(PIN_ENABLE_TIDY "Run clang-tidy on every compilation" OFF)
if(PIN_ENABLE_TIDY)
    find_program(PIN_CLANG_TIDY NAMES clang-tidy)
    if(PIN_CLANG_TIDY)
        set(CMAKE_CXX_CLANG_TIDY "${PIN_CLANG_TIDY}")
    else()
        message(WARNING "PIN_ENABLE_TIDY=ON but clang-tidy was not found")
    endif()
endif()

option(PIN_BUILD_TESTS "Build the test suite" ${PROJECT_IS_TOP_LEVEL})
option(PIN_BUILD_EXAMPLES "Build the examples" ${PROJECT_IS_TOP_LEVEL})
option(PIN_BUILD_BENCHMARKS "Build the benchmarks (fetches Google Benchmark)" OFF)

if(PIN_BUILD_TESTS)
    include(FetchContent)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.12)
    FetchContent_MakeAvailable(doctest)

    add_executable(pin_tests
        tests/test_main.cpp
        tests/test_application.cpp
        tests/test_dependencies.cpp)
    target_link_libraries(pin_tests PRIVATE pin doctest::doctest)

    enable_testing()
    add_test(NAME pin_tests COMMAND pin_tests)
    set_tests_properties(pin_tests PROPERTIES TIMEOUT 120)
endif()

if(PIN_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(PIN_BUILD_BENCHMARKS)
    add_subdirectory(benchmarks)
endif()
