cmake_minimum_required(VERSION 3.10)
project(serial_debug VERSION 2024)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 COMPONENTS Core Gui Widgets SerialPort)
if (NOT Qt6_FOUND)
    find_package(Qt5 REQUIRED COMPONENTS Core Gui Widgets SerialPort)
endif()

add_executable(serial_debug
    main.cpp
    mainwindow.cpp
    mainwindow.h
)

if (Qt6_FOUND)
    target_link_libraries(serial_debug
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::SerialPort
    )
else()
    target_link_libraries(serial_debug
        Qt5::Core
        Qt5::Gui
        Qt5::Widgets
        Qt5::SerialPort
    )
endif()

if(WIN32)
    set_target_properties(serial_debug PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
