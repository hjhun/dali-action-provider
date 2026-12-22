# Tizen x86_64 cross-compile toolchain using tizen_10.0 base rootstrap +
# local GBS-built overlay sysroot.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR x86_64)

if(NOT DEFINED TIZEN_SYSROOT OR TIZEN_SYSROOT STREQUAL "")
  if(DEFINED ENV{TIZEN_SYSROOT} AND NOT "$ENV{TIZEN_SYSROOT}" STREQUAL "")
    set(TIZEN_SYSROOT "$ENV{TIZEN_SYSROOT}")
  else()
    set(TIZEN_SYSROOT "${CMAKE_CURRENT_LIST_DIR}/../.work/sysroot-x86_64")
  endif()
endif()
set(TIZEN_SYSROOT "${TIZEN_SYSROOT}" CACHE PATH "Tizen x86_64 overlay sysroot" FORCE)

# CMake loads this file again, without the cache, to check the compiler.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES TIZEN_SYSROOT)

# The compiler is, in this order:
#   1. the host GCC when TIZEN_USE_HOST_GCC=1 is in the environment;
#   2. the one in TIZEN_GCC_BIN (cache or environment), which must exist;
#   3. GCC 9.2 of the Tizen Studio in TIZEN_STUDIO_HOME or ~/tizen-studio;
#   4. the host GCC, with a warning.
if((NOT DEFINED TIZEN_GCC_BIN OR TIZEN_GCC_BIN STREQUAL "") AND DEFINED ENV{TIZEN_GCC_BIN})
  set(TIZEN_GCC_BIN "$ENV{TIZEN_GCC_BIN}")
endif()
if(DEFINED TIZEN_GCC_BIN AND NOT TIZEN_GCC_BIN STREQUAL "")
  set(_tizen_gcc_bin "${TIZEN_GCC_BIN}")
  list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES TIZEN_GCC_BIN)
elseif(DEFINED ENV{TIZEN_STUDIO_HOME} AND NOT "$ENV{TIZEN_STUDIO_HOME}" STREQUAL "")
  set(_tizen_gcc_bin "$ENV{TIZEN_STUDIO_HOME}/tools/x86_64-linux-gnu-gcc-9.2/bin")
else()
  set(_tizen_gcc_bin "$ENV{HOME}/tizen-studio/tools/x86_64-linux-gnu-gcc-9.2/bin")
endif()

if(DEFINED ENV{TIZEN_USE_HOST_GCC} AND "$ENV{TIZEN_USE_HOST_GCC}" STREQUAL "1")
  set(CMAKE_C_COMPILER /usr/bin/gcc)
  set(CMAKE_CXX_COMPILER /usr/bin/g++)
elseif(EXISTS "${_tizen_gcc_bin}/x86_64-linux-gnu-g++")
  set(CMAKE_C_COMPILER "${_tizen_gcc_bin}/x86_64-linux-gnu-gcc")
  set(CMAKE_CXX_COMPILER "${_tizen_gcc_bin}/x86_64-linux-gnu-g++")
elseif(DEFINED TIZEN_GCC_BIN AND NOT TIZEN_GCC_BIN STREQUAL "")
  message(FATAL_ERROR "x86_64 compiler not found: ${TIZEN_GCC_BIN}/x86_64-linux-gnu-g++. Correct TIZEN_GCC_BIN.")
else()
  get_property(_tizen_in_try_compile GLOBAL PROPERTY IN_TRY_COMPILE)
  if(NOT _tizen_in_try_compile)
    message(WARNING "x86_64 compiler not found: ${_tizen_gcc_bin}/x86_64-linux-gnu-g++. Using the host /usr/bin/g++ instead. Set TIZEN_GCC_BIN to a compiler directory, or TIZEN_USE_HOST_GCC=1 to choose the host compiler.")
  endif()
  set(CMAKE_C_COMPILER /usr/bin/gcc)
  set(CMAKE_CXX_COMPILER /usr/bin/g++)
endif()

set(CMAKE_SYSROOT "${TIZEN_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${TIZEN_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Ensure pkg-config resolves strictly inside the overlay sysroot.
set(ENV{PKG_CONFIG_DIR} "")
set(ENV{PKG_CONFIG_LIBDIR} "${TIZEN_SYSROOT}/usr/lib64/pkgconfig:${TIZEN_SYSROOT}/usr/lib/pkgconfig:${TIZEN_SYSROOT}/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${TIZEN_SYSROOT}")

# Let linker find transitive shared libs inside the sysroot; third-party runtime
# transitive libs that only exist on Tizen 11 target image are resolved at
# runtime on device (direct symbols in our targets remain strictly checked).
set(CMAKE_EXE_LINKER_FLAGS_INIT
  "-Wl,--allow-shlib-undefined -Wl,--unresolved-symbols=ignore-in-shared-libs -Wl,-rpath-link=${TIZEN_SYSROOT}/usr/lib64 -Wl,-rpath-link=${TIZEN_SYSROOT}/usr/lib -Wl,-rpath-link=${TIZEN_SYSROOT}/lib64 -Wl,-rpath-link=${TIZEN_SYSROOT}/lib")
set(CMAKE_SHARED_LINKER_FLAGS_INIT
  "-Wl,--allow-shlib-undefined -Wl,--unresolved-symbols=ignore-in-shared-libs -Wl,-rpath-link=${TIZEN_SYSROOT}/usr/lib64 -Wl,-rpath-link=${TIZEN_SYSROOT}/usr/lib -Wl,-rpath-link=${TIZEN_SYSROOT}/lib64 -Wl,-rpath-link=${TIZEN_SYSROOT}/lib")
