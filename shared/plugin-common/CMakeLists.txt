cmake_minimum_required(VERSION 3.16)

option(PLUGIN_COMMON_WITH_TIZEN "Build plugin IPC bridge client with Tizen rpc-port" ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)

add_library(plugin-common STATIC
  src/plugin_abi.cc
  src/plugin_bridge_client.cc
)
target_include_directories(plugin-common PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(plugin-common PUBLIC cxx_std_17)
target_compile_options(plugin-common PRIVATE -Wall -Wextra -Werror)
target_link_libraries(plugin-common PUBLIC
  action-core
  PkgConfig::JSONCPP
)

if(PLUGIN_COMMON_WITH_TIZEN)
  target_compile_definitions(plugin-common PUBLIC PLUGIN_COMMON_WITH_TIZEN=1)
  pkg_check_modules(RPC_PORT REQUIRED IMPORTED_TARGET rpc-port)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  target_link_libraries(plugin-common PUBLIC
    PkgConfig::RPC_PORT
    PkgConfig::DLOG
  )
endif()

if(BUILD_TESTING)
  add_executable(plugin-common-tests tests/plugin_common_test.cc)
  target_link_libraries(plugin-common-tests PRIVATE plugin-common GTest::gtest_main dl)
  target_compile_options(plugin-common-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME plugin-common-tests COMMAND plugin-common-tests)
endif()
