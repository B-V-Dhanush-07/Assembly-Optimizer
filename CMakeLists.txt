# Builds the GUI (Qt Widgets, C++ only).  The command-line tool is still built by the Makefile.
#
#   cmake -S . -B build/gui -DCMAKE_BUILD_TYPE=Release
#   cmake --build build/gui -j
#   ./dist/asmopt-gui [file.s]
#
# (or just:  make gui)
cmake_minimum_required(VERSION 3.16)
project(AssemblyOptimizerGui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Qt 6 if installed, otherwise Qt 5.
find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Widgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)   # gui/resources.qrc: the RISC-V reference card pages

# Same sources the Makefile compiles into asmopt (everything except main.cpp and tests).
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS
     ${CMAKE_SOURCE_DIR}/src/*.cpp
     ${CMAKE_SOURCE_DIR}/src/AssemblyLines/*.cpp
     ${CMAKE_SOURCE_DIR}/src/AssemblyLines/Instruction/*.cpp)
add_library(asmcore STATIC ${CORE_SOURCES})
target_include_directories(asmcore PUBLIC ${CMAKE_SOURCE_DIR})

# every .cpp / .h in gui/ is picked up automatically: just add a file there and re-run make gui
file(GLOB GUI_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/gui/*.cpp ${CMAKE_SOURCE_DIR}/gui/*.h)
add_executable(asmopt-gui MACOSX_BUNDLE ${GUI_SOURCES} ${CMAKE_SOURCE_DIR}/gui/resources.qrc)
target_link_libraries(asmopt-gui PRIVATE asmcore Qt${QT_VERSION_MAJOR}::Widgets)
set(GUI_OUTPUT_DIR "${CMAKE_SOURCE_DIR}/dist" CACHE PATH "Folder for the finished asmopt-gui")
set_target_properties(asmopt-gui PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY         "${GUI_OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${GUI_OUTPUT_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG   "${GUI_OUTPUT_DIR}")