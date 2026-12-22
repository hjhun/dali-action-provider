cmake_minimum_required(VERSION 3.16)
project(dali-action-provider LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# Everything is linked statically into plugin .so files that run in the
# launcher process: export only what is marked (TIZEN_ACTION_EXECUTE), and
# keep neither unused code nor unused DT_NEEDED entries.
set(CMAKE_C_VISIBILITY_PRESET hidden)
set(CMAKE_CXX_VISIBILITY_PRESET hidden)
set(CMAKE_VISIBILITY_INLINES_HIDDEN ON)
add_compile_options(-ffunction-sections -fdata-sections)
add_link_options(
  -Wl,--as-needed
  -Wl,--gc-sections
  -Wl,--exclude-libs,ALL
)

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

add_subdirectory(shared/oneui-dali)
add_subdirectory(shared/view-gen)
add_subdirectory(shared/action-common)
add_subdirectory(shared/service-common)
add_subdirectory(shared/plugin-common)

if(BUILD_TIZEN_APPS OR BUILD_TESTING)
  add_subdirectory(apps/settings)
  add_subdirectory(apps/calendar)
  add_subdirectory(apps/reminder)
  add_subdirectory(apps/photo)
  add_subdirectory(apps/health)
  add_subdirectory(apps/music)
  add_subdirectory(apps/video)
  add_subdirectory(apps/broadcast)
  add_subdirectory(apps/art)
  add_subdirectory(apps/camera)
  add_subdirectory(apps/iot)
  add_subdirectory(apps/gaming)
  add_subdirectory(apps/multiview)
  add_subdirectory(apps/browser)
  add_subdirectory(apps/screenshare)
  add_subdirectory(apps/system)
  add_subdirectory(apps/appaccount)
  add_subdirectory(apps/profile)
  add_subdirectory(apps/context)
  add_subdirectory(apps/home)
  add_subdirectory(apps/presentation)
  add_subdirectory(apps/securitycenter)
  add_subdirectory(plugins/app)
  add_subdirectory(plugins/control)
  add_subdirectory(plugins/screen)
endif()
