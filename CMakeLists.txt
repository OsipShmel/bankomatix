cmake_minimum_required(VERSION 3.16)
project(bankomatix LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(atm_core
    include/bankomatix/atm_service.h
    include/bankomatix/atm_state.h
    include/bankomatix/cash.h
    include/bankomatix/state_store.h
    src/atm_service.cpp
    src/atm_state.cpp
    src/cash.cpp
)
target_include_directories(atm_core PUBLIC include)
target_compile_features(atm_core PUBLIC cxx_std_17)

add_library(atm_storage
    include/bankomatix/journal_state_store.h
    src/atomic_file.h
    src/atomic_file.cpp
    src/journal_state_store.cpp
)
target_link_libraries(atm_storage PUBLIC atm_core)

option(BUILD_ATM_UI "Build the Qt Widgets application" ON)
if(BUILD_ATM_UI)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_library(atm_widgets ui/atm_window.cpp ui/atm_window.h)
    target_include_directories(atm_widgets PUBLIC ui)
    target_link_libraries(atm_widgets PUBLIC atm_core Qt6::Widgets)

    add_executable(bankomatix WIN32 main.cpp)
    target_link_libraries(bankomatix PRIVATE atm_widgets atm_storage)
    if(MSVC)
        target_compile_options(atm_widgets PUBLIC /utf-8)
    endif()
endif()

option(BUILD_DOCS "Enable the Doxygen documentation target" OFF)
if(BUILD_DOCS)
    find_package(Doxygen REQUIRED)
    set(DOXYGEN_OUTPUT_DIRECTORY docs)
    set(DOXYGEN_USE_MDFILE_AS_MAINPAGE "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
    set(DOXYGEN_EXTRACT_ALL YES)
    set(DOXYGEN_SOURCE_BROWSER YES)
    set(DOXYGEN_QUIET YES)
    doxygen_add_docs(docs README.md include src ui main.cpp)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(GTest CONFIG QUIET)
    if(NOT TARGET GTest::gtest_main)
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW)
        endif()
        set(BUILD_GMOCK OFF)
        set(INSTALL_GTEST OFF)
        if(MSVC)
            set(gtest_force_shared_crt ON)
        endif()
        FetchContent_Declare(googletest
            URL https://github.com/google/googletest/releases/download/v1.17.0/googletest-1.17.0.tar.gz
            URL_HASH SHA256=65fab701d9829d38cb77c14acdc431d2108bfdbf8979e40eb8ae567edf10b27c
        )
        FetchContent_MakeAvailable(googletest)
    endif()

    add_executable(atm_tests
        tests/atm_service_test.cpp
        tests/cash_test.cpp
        tests/journal_state_store_test.cpp
    )
    target_link_libraries(atm_tests PRIVATE atm_storage GTest::gtest_main)
    include(GoogleTest)
    if(CMAKE_CROSSCOMPILING AND NOT CMAKE_CROSSCOMPILING_EMULATOR)
        gtest_add_tests(TARGET atm_tests)
    else()
        gtest_discover_tests(atm_tests)
    endif()
    if(BUILD_ATM_UI)
        add_executable(atm_ui_tests tests/atm_window_test.cpp)
        target_link_libraries(atm_ui_tests PRIVATE atm_widgets atm_storage GTest::gtest)
        add_test(NAME atm_ui_tests COMMAND atm_ui_tests)
        set_tests_properties(atm_ui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
endif()
