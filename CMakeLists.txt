cmake_minimum_required(VERSION 3.20)
project(nbt_speedcams VERSION 0.1.1 LANGUAGES NONE)
find_package(Python3 REQUIRED COMPONENTS Interpreter)
include(cmake/qnx-arm.cmake)
add_custom_target(SpeedCam ALL
  COMMAND "${Python3_EXECUTABLE}" -B tools/build/build.py
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  SOURCES rhmiapp/SpeedCam.cpp rhmiapp/SpeedCam.xml rhmiapp/SpeedCam.manifest
          tools/build/build.py assets/icons/55001.png
  VERBATIM)
add_custom_target(emulator-test
  COMMAND "${Python3_EXECUTABLE}" -B tools/emulator/test.py
  WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
  USES_TERMINAL VERBATIM)

