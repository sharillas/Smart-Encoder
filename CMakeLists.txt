cmake_minimum_required(VERSION 3.21)

project(SmartEncoder VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets)
qt_standard_project_setup()

set(SE_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    resources/resources.qrc
)

set(SE_HEADERS
    src/MainWindow.h
)

qt_add_executable(SmartEncoder WIN32 ${SE_SOURCES} ${SE_HEADERS})

target_include_directories(SmartEncoder PRIVATE src)
target_link_libraries(SmartEncoder PRIVATE Qt6::Widgets)

set_target_properties(SmartEncoder PROPERTIES
    OUTPUT_NAME "SmartEncoder"
    WIN32_EXECUTABLE ON
)
