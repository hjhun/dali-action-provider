cmake_minimum_required(VERSION 3.16)

option(ACTION_COMMON_WITH_DALI "Build OneUiAppBase with DALi & dali-application" ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
find_package(Threads REQUIRED)

add_library(action-common STATIC
  src/annotated_view_registry.cc
  src/state_store.cc
  src/trace_log.cc
  src/oneui_app_base.cc
)
target_include_directories(action-common PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(action-common PUBLIC cxx_std_17)
target_compile_options(action-common PRIVATE -Wall -Wextra -Werror)
target_link_libraries(action-common PUBLIC
  oneui-dali
  PkgConfig::SQLITE3
  Threads::Threads
)

if(ACTION_COMMON_WITH_DALI)
  target_compile_definitions(action-common PUBLIC ACTION_COMMON_WITH_DALI=1)
  pkg_check_modules(DALI_APPLICATION REQUIRED IMPORTED_TARGET dali-application)
  pkg_check_modules(CAPI_APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  pkg_check_modules(GLIB2 REQUIRED IMPORTED_TARGET glib-2.0)
  target_link_libraries(action-common PUBLIC
    PkgConfig::DALI_APPLICATION
    PkgConfig::CAPI_APP_COMMON
    PkgConfig::DLOG
    PkgConfig::GLIB2
  )
endif()

if(BUILD_TESTING)
  add_executable(action-common-tests tests/action_common_test.cc)
  target_link_libraries(action-common-tests PRIVATE action-common GTest::gtest_main)
  target_compile_options(action-common-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME action-common-tests COMMAND action-common-tests)
endif()
