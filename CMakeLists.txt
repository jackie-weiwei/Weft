cmake_minimum_required(VERSION 3.24)

if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    project(Weft LANGUAGES CXX)
endif()

add_library(weft_core INTERFACE)
add_library(Weft::Core ALIAS weft_core)
add_library(deui_core ALIAS weft_core)
target_include_directories(weft_core INTERFACE include)
target_compile_features(weft_core INTERFACE cxx_std_20)

if(WIN32 AND MSVC)
    add_library(weft_win32 INTERFACE)
    add_library(Weft::Win32 ALIAS weft_win32)
    add_library(DeUI::Win32 ALIAS weft_win32)
    add_library(deui_win32 ALIAS weft_win32)
    target_link_libraries(weft_win32 INTERFACE
        Weft::Core d2d1 dwrite dwmapi gdiplus imm32 ole32 windowscodecs)
    target_compile_options(weft_win32 INTERFACE /utf-8)
endif()

if(UNIX AND NOT APPLE)
    find_package(X11 QUIET)
    if(X11_FOUND)
        add_library(weft_linux INTERFACE)
        add_library(Weft::Linux ALIAS weft_linux)
        add_library(deui_linux ALIAS weft_linux)
        target_link_libraries(weft_linux INTERFACE Weft::Core)
        if(TARGET X11::X11)
            target_link_libraries(weft_linux INTERFACE X11::X11)
        else()
            target_include_directories(weft_linux INTERFACE ${X11_INCLUDE_DIR})
            target_link_libraries(weft_linux INTERFACE ${X11_LIBRARIES})
        endif()
    endif()
endif()

option(WEFT_BUILD_EXAMPLES "Build the Weft Windows examples." OFF)
if(WEFT_BUILD_EXAMPLES)
    if(NOT TARGET Weft::Win32)
        message(FATAL_ERROR "The Weft examples require Windows and MSVC.")
    endif()

    function(add_weft_example name)
        add_executable(weft_${name} WIN32 examples/${name}/main.cpp)
        target_compile_options(weft_${name} PRIVATE /permissive-)
        target_link_options(weft_${name} PRIVATE /ENTRY:mainCRTStartup)
        target_link_libraries(weft_${name} PRIVATE Weft::Win32)
    endfunction()

    add_weft_example(hello_world)
    add_weft_example(dashboard)
    add_weft_example(task_queue)
    add_weft_example(signal_studio)
    add_weft_example(backend_switch)
    add_weft_example(color_lab)
    add_weft_example(weekend_atlas)
    add_weft_example(sunroom_planner)

    set(weekend_atlas_photo "${CMAKE_CURRENT_SOURCE_DIR}/examples/weekend_atlas/assets/lisbon.jpg")
    set(weekend_atlas_assets "$<TARGET_FILE_DIR:weft_weekend_atlas>/weft_weekend_atlas_assets")
    add_custom_target(weft_weekend_atlas_assets
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${weekend_atlas_assets}"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${weekend_atlas_photo}" "${weekend_atlas_assets}/lisbon.jpg"
        DEPENDS "${weekend_atlas_photo}"
        VERBATIM)
    add_dependencies(weft_weekend_atlas weft_weekend_atlas_assets)
endif()

if(NOT DEFINED WEFT_BUILD_TESTS AND DEFINED DEUI_BUILD_TESTS)
    set(WEFT_BUILD_TESTS "${DEUI_BUILD_TESTS}")
endif()
option(WEFT_BUILD_TESTS "Build Weft test executables." OFF)

if(WEFT_BUILD_TESTS)
    include(CTest)

    function(add_weft_test target source library)
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE ${library})
        if(MSVC)
            target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
        else()
            target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        endif()

        add_test(NAME ${target} COMMAND ${target})
        set_tests_properties(${target} PROPERTIES TIMEOUT 30)
    endfunction()

    add_weft_test(weft_core_tests tests/CoreTests.cpp Weft::Core)
    add_weft_test(weft_textbox_state_tests tests/TextBoxStateTests.cpp Weft::Core)
    add_weft_test(weft_modal_focus_tests tests/ModalFocusTests.cpp Weft::Core)

    if(TARGET Weft::Win32)
        add_weft_test(weft_async_lifecycle_tests tests/AsyncLifecycleTests.cpp Weft::Win32)
        add_weft_test(weft_win32_interaction_tests tests/Win32InteractionTests.cpp Weft::Win32)
    endif()
endif()
