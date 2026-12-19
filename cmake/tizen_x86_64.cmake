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

if(NOT DEFINED TIZEN_GCC_BIN OR TIZEN_GCC_BIN STREQUAL "")
  set(TIZEN_GCC_BIN "/home/hjhun/tizen-studio/tools/x86_64-linux-gnu-gcc-9.2/bin")
endif()

# Prefer host modern GCC when targeting x86_64 Tizen 10+/11 sysroot if Tizen
# Studio GCC 9.2 lacks C++17/20 features or mismatches libstdc++ ABI.
if(DEFINED ENV{TIZEN_USE_HOST_GCC} AND "$ENV{TIZEN_USE_HOST_GCC}" STREQUAL "1")
  set(CMAKE_C_COMPILER /usr/bin/gcc)
  set(CMAKE_CXX_COMPILER /usr/bin/g++)
elseif(EXISTS "${TIZEN_GCC_BIN}/x86_64-linux-gnu-g++")
  set(CMAKE_C_COMPILER "${TIZEN_GCC_BIN}/x86_64-linux-gnu-gcc")
  set(CMAKE_CXX_COMPILER "${TIZEN_GCC_BIN}/x86_64-linux-gnu-g++")
else()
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
