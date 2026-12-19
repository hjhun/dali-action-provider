cmake_minimum_required(VERSION 3.16)

add_library(settings-domain STATIC
  src/settings_store.cc
)
target_include_directories(settings-domain PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/src
)
target_compile_features(settings-domain PUBLIC cxx_std_17)
target_compile_options(settings-domain PRIVATE -Wall -Wextra -Werror)
target_link_libraries(settings-domain PUBLIC action-common)

if(BUILD_TIZEN_APPS)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(RPC_PORT REQUIRED IMPORTED_TARGET rpc-port)
  pkg_check_modules(BUNDLE REQUIRED IMPORTED_TARGET bundle)
  pkg_check_modules(GLIB2 REQUIRED IMPORTED_TARGET glib-2.0)
  pkg_check_modules(DLOG REQUIRED IMPORTED_TARGET dlog)
  pkg_check_modules(APP_CONTROL REQUIRED IMPORTED_TARGET capi-appfw-app-control)
  pkg_check_modules(APP_COMMON REQUIRED IMPORTED_TARGET capi-appfw-app-common)

  # Compile actionc-generated C++ stubs as static objects (never hand-edit).
  add_library(settings-gen-view STATIC gen/ImplView.cc)
  target_include_directories(settings-gen-view PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/gen)
  target_compile_features(settings-gen-view PUBLIC cxx_std_17)
  target_link_libraries(settings-gen-view PUBLIC
    PkgConfig::RPC_PORT PkgConfig::BUNDLE PkgConfig::GLIB2 PkgConfig::DLOG PkgConfig::APP_COMMON dl
  )

  add_library(settings-gen-tidl STATIC gen/ImplSettings.cc)
  target_include_directories(settings-gen-tidl PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/gen)
  target_compile_features(settings-gen-tidl PUBLIC cxx_std_17)
  target_link_libraries(settings-gen-tidl PUBLIC
    PkgConfig::RPC_PORT PkgConfig::BUNDLE PkgConfig::GLIB2 PkgConfig::DLOG PkgConfig::APP_COMMON dl
  )

  # 1. Foreground <ui-application> (One UI + Common_View 3 + FG TIDL 2 + AppControl 1)
  add_executable(dali-settings-ui src/settings_ui_main.cc)
  target_compile_options(dali-settings-ui PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(dali-settings-ui PRIVATE
    settings-domain
    action-common
    oneui-dali
    settings-gen-view
    settings-gen-tidl
    PkgConfig::APP_CONTROL
    PkgConfig::DLOG
  )

  # 2. Background <service-application> (BG TIDL 6 + Plugin IPC bridge for 13)
  add_executable(dali-settings-service
    src/settings_service_main.cc
    src/plugin/settings_plugin_handler.cc
  )
  target_compile_options(dali-settings-service PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(dali-settings-service PRIVATE
    settings-domain
    service-common
    plugin-common
    action-common
    settings-gen-tidl
    PkgConfig::DLOG
  )

  # 3. Bundled Plugin .so libraries (13 plugin actions across 4 .so modules)
  function(add_settings_plugin TARGET_NAME OUTPUT_NAME SRC_FILE)
    add_library(${TARGET_NAME} SHARED ${SRC_FILE})
    set_target_properties(${TARGET_NAME} PROPERTIES
      OUTPUT_NAME "${OUTPUT_NAME}"
      PREFIX "lib"
      C_VISIBILITY_PRESET hidden
      CXX_VISIBILITY_PRESET hidden
    )
    target_compile_options(${TARGET_NAME} PRIVATE -Wall -Wextra -Werror)
    target_link_libraries(${TARGET_NAME} PRIVATE
      plugin-common
      action-common
    )
  endfunction()

  add_settings_plugin(settings-plugin-actions settings-plugin-actions
    src/plugins/settings_plugin_actions.cc)
  add_settings_plugin(action-settings-bluetooth-speaker action-settings-bluetooth-speaker
    src/plugins/bt_speaker_plugin.cc)
  add_settings_plugin(networkspeaker-plugin-actions networkspeaker-plugin-actions
    src/plugins/network_speaker_plugin.cc)
  add_settings_plugin(action-magnification-get-zoom action-magnification-get-zoom
    src/plugins/magnification_zoom_plugin.cc)

  configure_file(
    ${CMAKE_CURRENT_SOURCE_DIR}/tizen-manifest.xml.in
    ${CMAKE_CURRENT_BINARY_DIR}/tizen-manifest.xml
    COPYONLY
  )
endif()

if(BUILD_TESTING)
  add_executable(settings-domain-tests tests/settings_store_test.cc)
  target_link_libraries(settings-domain-tests PRIVATE settings-domain GTest::gtest_main)
  target_compile_options(settings-domain-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME settings-domain-tests COMMAND settings-domain-tests)
endif()
