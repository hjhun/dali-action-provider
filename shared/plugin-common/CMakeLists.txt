cmake_minimum_required(VERSION 3.16)

find_package(PkgConfig REQUIRED)
pkg_check_modules(JSONCPP REQUIRED IMPORTED_TARGET jsoncpp)

add_library(plugin-common STATIC
  src/plugin_abi.cc
)
target_include_directories(plugin-common PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(plugin-common PUBLIC cxx_std_17)
target_compile_options(plugin-common PRIVATE -Wall -Wextra -Werror)
target_link_libraries(plugin-common PUBLIC
  action-common
  PkgConfig::JSONCPP
)

if(BUILD_TESTING)
  add_executable(plugin-common-tests tests/plugin_common_test.cc)
  target_link_libraries(plugin-common-tests PRIVATE plugin-common GTest::gtest_main)
  target_compile_options(plugin-common-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME plugin-common-tests COMMAND plugin-common-tests)
endif()
