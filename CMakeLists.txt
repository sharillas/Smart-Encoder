cmake_minimum_required(VERSION 3.21)

project(SmartEncoder VERSION 2.20.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Codigo-fonte em UTF-8 (acentos, "â€”", "Â·", "Â©" nos textos da interface).
# Sem isto o MSVC le os .cpp como cp1252 e esses caracteres saem corrompidos.
if(MSVC)
    add_compile_options(/utf-8)
endif()
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
qt_standard_project_setup()

set(SE_SOURCES
    src/main.cpp
    src/MainWindow.cpp
    src/WinDark.cpp
    src/core/Settings.cpp
    src/core/Tools.cpp
    src/core/Probe.cpp
    src/core/Codecs.cpp
    src/core/JobRunner.cpp
    src/core/Downloader.cpp
    src/core/SysMonitor.cpp
    src/core/Queue.cpp
    src/core/UpdateChecker.cpp
    src/core/AutoUpdater.cpp
    src/ui/ProgressDelegate.cpp
    src/ui/CollapsibleSection.cpp
    src/core/FrameGrabber.cpp
    src/ui/Timeline.cpp
    src/ui/EditorTab.cpp
    src/ui/PlayerTab.cpp
    src/player/MpvApi.cpp
    resources/resources.qrc
)

if(WIN32)
    list(APPEND SE_SOURCES resources/app.rc)
endif()

set(SE_HEADERS
    src/MainWindow.h
    src/WinDark.h
    src/core/Settings.h
    src/core/Tools.h
    src/core/Probe.h
    src/core/Codecs.h
    src/core/Job.h
    src/core/JobRunner.h
    src/core/Downloader.h
    src/core/SysMonitor.h
    src/core/Queue.h
    src/core/UpdateChecker.h
    src/core/AutoUpdater.h
    src/ui/ProgressDelegate.h
    src/ui/CollapsibleSection.h
    src/core/EditList.h
    src/core/FrameGrabber.h
    src/ui/Timeline.h
    src/ui/EditorTab.h
    src/ui/PlayerTab.h
    src/player/MpvApi.h
)

qt_add_executable(SmartEncoder WIN32 ${SE_SOURCES} ${SE_HEADERS})

target_include_directories(SmartEncoder PRIVATE src src/core third_party/mpv/include)
target_link_libraries(SmartEncoder PRIVATE Qt6::Widgets Qt6::Network)
target_compile_definitions(SmartEncoder PRIVATE SE_VERSION="${PROJECT_VERSION}")

if(WIN32)
    target_link_libraries(SmartEncoder PRIVATE dwmapi pdh shell32)
endif()

set_target_properties(SmartEncoder PROPERTIES
    OUTPUT_NAME "SmartEncoder"
    WIN32_EXECUTABLE ON
)

# ---------------------------------------------------------------------
# Helper nativo NotchLC (encoder VfW). Console app independente do Qt:
# recebe frames RGBA pelo stdin, codifica via ICCompress e escreve o .mov
# final diretamente (mdat/co64 de 64 bits, sem limite de 4 GB).
# ---------------------------------------------------------------------
if(WIN32)
    add_executable(se_notchlc tools/notchlc/se_notchlc.cpp)
    target_link_libraries(se_notchlc PRIVATE vfw32)
    set_target_properties(se_notchlc PROPERTIES
        OUTPUT_NAME "se_notchlc"
        WIN32_EXECUTABLE OFF
    )
endif()
