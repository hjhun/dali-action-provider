cmake_minimum_required(VERSION 3.16)

# actionc-generated stub of Tizen.Action.View, shared by every UI application.
# Never edit gen/ by hand: regenerate it with scripts/gen_actions.py.
if(BUILD_TIZEN_APPS OR BUILD_TESTING)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(RPC_PORT REQUIRED IMPORTED_TARGET rpc-port)
  pkg_check_modules(BUNDLE REQUIRED IMPORTED_TARGET bundle)
  pkg_check_modules(GLIB2 REQUIRED IMPORTED_TARGET glib-2.0)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  pkg_check_modules(APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)

  add_library(view-gen STATIC gen/ImplView.cc)
  target_include_directories(view-gen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/gen)
  target_compile_features(view-gen PUBLIC cxx_std_17)
  target_link_libraries(view-gen PUBLIC
    PkgConfig::RPC_PORT
    PkgConfig::BUNDLE
    PkgConfig::GLIB2
    PkgConfig::DLOG
    PkgConfig::APP_COMMON
    ${CMAKE_DL_LIBS}
  )
endif()
