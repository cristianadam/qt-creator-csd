cmake_minimum_required(VERSION 3.20)

project(CSDPlugin)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(QtCreator REQUIRED COMPONENTS Core ProjectExplorer Debugger Help)
find_package(Qt6 COMPONENTS Widgets REQUIRED)

# Add a CMake option that enables building your plugin with tests.
# You don't want your released plugin binaries to contain tests,
# so make that default to 'NO'.
# Enable tests by passing -DWITH_TESTS=ON to CMake.
option(WITH_TESTS "Builds with tests" NO)

if(WITH_TESTS)
  # Look for QtTest
  find_package(Qt6 REQUIRED COMPONENTS Test)

  # Tell CMake functions like add_qtc_plugin about the QtTest component.
  set(IMPLICIT_DEPENDS Qt::Test)

  # Enable ctest for auto tests.
  enable_testing()
endif()

if(APPLE)
  list(APPEND CSD_PLATFORM_SOURCES src/maccorners.mm src/maccorners.h)
  list(APPEND CSD_PLATFORM_SOURCES src/csdcornersstyle.cpp src/csdcornersstyle.h)
endif()

add_qtc_plugin(CSDPlugin
  LONG_DESCRIPTION_MD README.md
  PLUGIN_DEPENDS
    QtCreator::Core
    QtCreator::ProjectExplorer
    QtCreator::Debugger
    QtCreator::Help
  DEPENDS
    Qt::Widgets
    QtCreator::ExtensionSystem
    QtCreator::Utils
  SOURCES
    csd.qrc
    src/plugin.cpp src/plugin.h
    src/csdtr.h
    src/csdsettings.cpp src/csdsettings.h
    src/captionbuttonstyle.h
    src/titlebaritem.h
    src/csdtitlebar.cpp src/csdtitlebar.h
    src/csdtargetselector.cpp src/csdtargetselector.h
    src/csdtitlebarbutton.cpp src/csdtitlebarbutton.h
    src/linuxcsd.cpp src/linuxcsd.h
    ${CSD_PLATFORM_SOURCES}
    README.md
)
