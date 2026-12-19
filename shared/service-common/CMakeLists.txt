cmake_minimum_required(VERSION 3.16)

option(SERVICE_COMMON_WITH_TIZEN "Build ServiceAppBase with service_app_main" ON)

add_library(service-common STATIC
  src/plugin_bridge_server.cc
  src/service_app_base.cc
)
target_include_directories(service-common PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(service-common PUBLIC cxx_std_17)
target_compile_options(service-common PRIVATE -Wall -Wextra -Werror)
target_link_libraries(service-common PUBLIC action-common plugin-common)

if(SERVICE_COMMON_WITH_TIZEN)
  target_compile_definitions(service-common PUBLIC SERVICE_COMMON_WITH_TIZEN=1)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(SERVICE_APP REQUIRED IMPORTED_TARGET capi-appfw-service-application)
  pkg_check_modules(CAPI_APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)
  pkg_check_modules(RPC_PORT REQUIRED IMPORTED_TARGET rpc-port)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  target_link_libraries(service-common PUBLIC
    PkgConfig::SERVICE_APP
    PkgConfig::CAPI_APP_COMMON
    PkgConfig::RPC_PORT
    PkgConfig::DLOG
  )
endif()

if(BUILD_TESTING)
  add_executable(service-common-tests tests/service_common_test.cc)
  target_link_libraries(service-common-tests PRIVATE service-common GTest::gtest_main)
  target_compile_options(service-common-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME service-common-tests COMMAND service-common-tests)
endif()
