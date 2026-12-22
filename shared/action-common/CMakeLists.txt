cmake_minimum_required(VERSION 3.16)

option(ACTION_COMMON_WITH_DALI "Build action-ui (OneUiAppBase, DALi)" ON)
option(ACTION_CORE_WITH_DLOG "Send trace events to dlog"
  ${ACTION_COMMON_WITH_DALI})

find_package(PkgConfig REQUIRED)
pkg_check_modules(SQLITE3 REQUIRED IMPORTED_TARGET sqlite3)
pkg_check_modules(TIZEN_CORE REQUIRED IMPORTED_TARGET tizen-core)
pkg_check_modules(GLIB2 REQUIRED IMPORTED_TARGET glib-2.0)
find_package(Threads REQUIRED)

# State, traces, view registry and workers. Services and plugin .so files link
# this, so it must not depend on DALi or the app framework.
add_library(action-core STATIC
  src/annotated_view_registry.cc
  src/state_db_path.cc
  src/state_store.cc
  src/tidl_worker_host.cc
  src/tizen_core_worker.cc
  src/trace_log.cc
)
target_include_directories(action-core PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(action-core PUBLIC cxx_std_17)
target_compile_options(action-core PRIVATE -Wall -Wextra -Werror)
target_link_libraries(action-core PUBLIC
  PkgConfig::SQLITE3
  PkgConfig::TIZEN_CORE
  PkgConfig::GLIB2
  Threads::Threads
)
if(ACTION_CORE_WITH_DLOG)
  target_compile_definitions(action-core PRIVATE ACTION_CORE_WITH_DLOG=1)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  target_link_libraries(action-core PUBLIC PkgConfig::DLOG)
endif()

# Common_Tizen.Action.View_* provider over the view registry.
if(TARGET view-gen)
  add_library(action-view STATIC src/annotated_view_service.cc)
  target_compile_features(action-view PUBLIC cxx_std_17)
  target_compile_options(action-view PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(action-view PUBLIC action-core view-gen)
endif()

if(ACTION_COMMON_WITH_DALI)
  pkg_check_modules(DALI_APPLICATION REQUIRED IMPORTED_TARGET dali-application)
  pkg_check_modules(CAPI_APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)

  # Base of the DALi One UI applications.
  add_library(action-ui STATIC
    src/dali_focus_tree.cc
    src/oneui_app_base.cc
    src/view_state_reader.cc
  )
  target_compile_features(action-ui PUBLIC cxx_std_17)
  target_compile_options(action-ui PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(action-ui PUBLIC
    action-core
    action-view
    oneui-dali
    PkgConfig::DALI_APPLICATION
    PkgConfig::CAPI_APP_COMMON
    PkgConfig::DLOG
  )
endif()

if(BUILD_TESTING)
  # dl: the tests replace system functions to inject faults.
  add_executable(action-core-tests tests/action_common_test.cc)
  target_link_libraries(action-core-tests PRIVATE
    action-core GTest::gtest_main ${CMAKE_DL_LIBS})
  target_compile_options(action-core-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME action-core-tests COMMAND action-core-tests)

  # Has its own copy of the worker, with test hooks, in place of the library's.
  add_executable(action-core-worker-tests
    src/tizen_core_worker.cc
    tests/tidl_worker_test.cc
  )
  target_include_directories(action-core-worker-tests PRIVATE src)
  target_compile_definitions(action-core-worker-tests PRIVATE
    ACTION_CORE_TEST_HOOKS=1)
  target_link_libraries(action-core-worker-tests PRIVATE
    action-core GTest::gtest_main ${CMAKE_DL_LIBS})
  target_compile_options(action-core-worker-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME action-core-worker-tests COMMAND action-core-worker-tests)

  add_executable(action-ui-refresh-tests tests/ui_refresh_test.cc)
  target_link_libraries(action-ui-refresh-tests PRIVATE
    action-core GTest::gtest_main)
  target_compile_options(action-ui-refresh-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME action-ui-refresh-tests COMMAND action-ui-refresh-tests)

  add_executable(action-view-tests tests/annotated_view_service_test.cc)
  target_link_libraries(action-view-tests PRIVATE
    action-view GTest::gtest_main)
  target_compile_options(action-view-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME action-view-tests COMMAND action-view-tests)
endif()
