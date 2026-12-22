cmake_minimum_required(VERSION 3.16)
project(SmartPetSystem VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
# The UI is built with C++ and layout managers; there are no .ui files.
set(CMAKE_AUTOUIC OFF)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

if(MINGW)
    add_compile_options(-finput-charset=UTF-8 -fexec-charset=UTF-8)
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets Network Sql Test)

add_subdirectory(common)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/device_simulator/CMakeLists.txt")
    add_subdirectory(device_simulator)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/qt_client/CMakeLists.txt")
    add_subdirectory(qt_client)
endif()

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
