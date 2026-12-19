cmake_minimum_required(VERSION 3.16)

if(BUILD_TIZEN_APPS)
  add_library(rpk-app-plugin SHARED src/plugin/app_plugin.cc)
  set_target_properties(rpk-app-plugin PROPERTIES OUTPUT_NAME "plugin-action-tv-app" PREFIX "lib" C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden)
  target_compile_options(rpk-app-plugin PRIVATE -Wall -Wextra -Werror)
  target_link_libraries(rpk-app-plugin PRIVATE plugin-common action-common)
  configure_file(${CMAKE_CURRENT_SOURCE_DIR}/tizen-manifest.xml.in ${CMAKE_CURRENT_BINARY_DIR}/tizen-manifest.xml COPYONLY)
endif()
