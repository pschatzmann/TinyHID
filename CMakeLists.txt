cmake_minimum_required(VERSION 3.16)
project(TinyHID VERSION 0.1.0 LANGUAGES CXX)

option(THID_BUILD_TESTS "Build the unit tests" ON)
option(THID_BUILD_TOOLS "Build the Linux command line tool thid-bridge" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Debug)
endif()

find_package(Threads REQUIRED)

# optional: BLE HID output on Linux (LinuxBLEHIDOutput) needs libdbus-1
option(THID_WITH_DBUS "Build the BlueZ BLE output (needs libdbus-1-dev)" ON)
if(THID_WITH_DBUS)
  find_package(PkgConfig)
  if(PkgConfig_FOUND)
    pkg_check_modules(DBUS IMPORTED_TARGET dbus-1)
  endif()
  if(NOT DBUS_FOUND)
    message(STATUS "libdbus-1 not found: thid-bridge without BLE output")
  endif()
endif()

# header-only library
add_library(TinyHID INTERFACE)
add_library(TinyHID::TinyHID ALIAS TinyHID)
target_include_directories(TinyHID INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
  $<INSTALL_INTERFACE:include>)
target_compile_features(TinyHID INTERFACE cxx_std_17)
target_link_libraries(TinyHID INTERFACE Threads::Threads)

set(THID_WARNINGS -Wall -Wextra -Wno-unused-parameter)

if(THID_BUILD_TESTS)
  enable_testing()
  foreach(t test_codec test_parser test_bridge test_ch9350 test_stream test_linux test_ps2)
    add_executable(${t} tests/${t}.cpp)
    target_link_libraries(${t} PRIVATE TinyHID)
    target_compile_options(${t} PRIVATE ${THID_WARNINGS})
    add_test(NAME ${t} COMMAND ${t})
  endforeach()
  # tests that need /dev/uinput + /dev/input access report "skipped" (exit code 77)
  set_tests_properties(test_linux PROPERTIES SKIP_RETURN_CODE 77)
  if(DBUS_FOUND)
    add_executable(test_ble_linux tests/test_ble_linux.cpp)
    target_link_libraries(test_ble_linux PRIVATE TinyHID PkgConfig::DBUS)
    target_compile_options(test_ble_linux PRIVATE ${THID_WARNINGS})
    add_test(NAME test_ble_linux COMMAND test_ble_linux)
  endif()
endif()

include(GNUInstallDirs)

if(THID_BUILD_TOOLS)
  add_executable(thid-bridge tools/thid-bridge/thid-bridge.cpp)
  target_link_libraries(thid-bridge PRIVATE TinyHID)
  target_compile_options(thid-bridge PRIVATE ${THID_WARNINGS})
  target_compile_definitions(thid-bridge PRIVATE THID_VERSION="${PROJECT_VERSION}")
  if(DBUS_FOUND)
    target_link_libraries(thid-bridge PRIVATE PkgConfig::DBUS)
    target_compile_definitions(thid-bridge PRIVATE THID_WITH_DBUS=1)
  endif()
  install(TARGETS thid-bridge RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  install(FILES tools/thid-bridge/70-thid-bridge.rules DESTINATION ${CMAKE_INSTALL_DATADIR}/thid-bridge)
endif()

install(DIRECTORY src/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
