find_package(Qt6 REQUIRED COMPONENTS Widgets)

qt_add_executable(gui_app
    src/main.cpp
    src/digital_board_widget.cpp
    src/mini_board_window.cpp
    src/sound_player.cpp
    src/main_window.cpp
)

set_target_properties(gui_app PROPERTIES
    AUTOMOC ON
    AUTOUIC ON
    AUTORCC ON
    WIN32_EXECUTABLE ON
    MACOSX_BUNDLE ON
)

target_link_libraries(gui_app PRIVATE
    StopWatch::Core
    Qt6::Widgets
    Project::Options
    Project::Warnings
    Project::StrictWarnings
)
set_target_properties(gui_app PROPERTIES OUTPUT_NAME "StopWatch-gui")
