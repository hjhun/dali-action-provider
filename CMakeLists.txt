cmake_minimum_required(VERSION 3.16)
project(dali-action-provider LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(BUILD_TESTING "Build GTest unit tests" OFF)
option(BUILD_TIZEN_APPS "Build Tizen UI/Service/Plugin targets" ON)

if(BUILD_TESTING)
  enable_testing()
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(GTEST REQUIRED IMPORTED_TARGET gtest)
  pkg_check_modules(GTEST_MAIN REQUIRED IMPORTED_TARGET gtest_main)
  if(NOT TARGET GTest::gtest_main)
    add_library(GTest::gtest_main ALIAS PkgConfig::GTEST_MAIN)
  endif()
endif()

include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/ActionCodegen.cmake)

add_subdirectory(shared/oneui-dali)
add_subdirectory(shared/action-common)
add_subdirectory(shared/service-common)
add_subdirectory(shared/plugin-common)

if(BUILD_TIZEN_APPS OR BUILD_TESTING)
  add_subdirectory(apps/settings)
endif()
