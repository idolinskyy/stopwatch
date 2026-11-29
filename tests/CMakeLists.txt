find_package(Catch2 3 QUIET)
if(NOT Catch2_FOUND)
    include(FetchContent)

    FetchContent_Declare(
        Catch2
        GIT_REPOSITORY https://github.com/catchorg/Catch2.git
        GIT_TAG v3.5.2
        SYSTEM)
    FetchContent_MakeAvailable(Catch2)
endif()

foreach(catch_target IN ITEMS Catch2 Catch2WithMain)
    if(TARGET ${catch_target})
        target_compile_options(${catch_target} PRIVATE
            $<$<CXX_COMPILER_ID:MSVC>:/w>
            $<$<OR:$<CXX_COMPILER_ID:Clang>,$<CXX_COMPILER_ID:AppleClang>,$<CXX_COMPILER_ID:GNU>>:-w>)
        set_target_properties(${catch_target} PROPERTIES COMPILE_WARNING_AS_ERROR OFF)
    endif()
endforeach()

add_executable(unit_tests
    test_stopwatch.cpp
    test_timer.cpp
    test_presets.cpp
    test_interval_timer.cpp
    test_sound_synth.cpp
    test_multi_timer.cpp
)

target_link_libraries(unit_tests PRIVATE
    StopWatch::Core
    Project::Options
    Catch2::Catch2WithMain
    Project::Warnings        # Підключаємо тільки базові, без StrictWarnings
)

include(Catch)
catch_discover_tests(unit_tests)

if(BUILD_GUI)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_executable(gui_tests
        test_mini_board.cpp
        ${PROJECT_SOURCE_DIR}/apps/gui/src/digital_board_widget.cpp
        ${PROJECT_SOURCE_DIR}/apps/gui/src/mini_board_window.cpp
    )
    target_include_directories(gui_tests PRIVATE ${PROJECT_SOURCE_DIR}/apps/gui/src)
    target_link_libraries(gui_tests PRIVATE
        StopWatch::Core
        Qt6::Widgets
        Project::Options
        Catch2::Catch2
        Project::Warnings
    )
    add_test(NAME mini_board_gui_tests COMMAND gui_tests)
    set_tests_properties(mini_board_gui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()
