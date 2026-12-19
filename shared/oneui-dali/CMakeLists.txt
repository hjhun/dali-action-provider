cmake_minimum_required(VERSION 3.16)

option(ONEUI_DALI_WITH_DALI "Build DALi UI components and stylesheet adapter" ON)

set(ONEUI_DALI_SOURCES
  src/tokens.cc
  src/responsive.cc
  src/trace_hook.cc
)
if(ONEUI_DALI_WITH_DALI)
  list(APPEND ONEUI_DALI_SOURCES
    src/style_sheet.cc
    src/components.cc
  )
endif()

add_library(oneui-dali STATIC ${ONEUI_DALI_SOURCES})
target_include_directories(oneui-dali PUBLIC
  ${CMAKE_CURRENT_SOURCE_DIR}/include
)
target_compile_features(oneui-dali PUBLIC cxx_std_17)
target_compile_options(oneui-dali PRIVATE -Wall -Wextra -Werror)

if(ONEUI_DALI_WITH_DALI)
  target_compile_definitions(oneui-dali PUBLIC ONEUI_DALI_WITH_DALI=1)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(DALI_CORE REQUIRED IMPORTED_TARGET dali2-core)
  pkg_check_modules(DALI_ADAPTOR REQUIRED IMPORTED_TARGET dali2-adaptor)
  pkg_check_modules(DALI_UI_FOUNDATION REQUIRED IMPORTED_TARGET dali2-ui-foundation)
  pkg_check_modules(DALI_UI_COMPONENTS REQUIRED IMPORTED_TARGET dali2-ui-components)
  target_link_libraries(oneui-dali PUBLIC
    PkgConfig::DALI_UI_COMPONENTS
    PkgConfig::DALI_UI_FOUNDATION
    PkgConfig::DALI_ADAPTOR
    PkgConfig::DALI_CORE
  )
endif()

if(BUILD_TESTING)
  add_executable(oneui-dali-tests tests/oneui_dali_test.cc)
  target_link_libraries(oneui-dali-tests PRIVATE oneui-dali GTest::gtest_main)
  target_compile_options(oneui-dali-tests PRIVATE -Wall -Wextra -Werror)
  add_test(NAME oneui-dali-tests COMMAND oneui-dali-tests)
endif()
