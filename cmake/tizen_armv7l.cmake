# Tizen armv7l (32-bit ARM, softfp) cross-compile toolchain using the
# tizen-10.0-device.core base rootstrap + a local overlay sysroot
# (scripts/build_sysroot_overlay.py --arch armv7l).
#
# The Tizen Studio arm-linux-gnueabi GCC defaults to -march=armv7-a+fp
# -mfloat-abi=softfp -mfpu=vfpv3-d16, which matches the rootstrap ELF flags
# (EABI5, soft-float ABI) so binaries load on a Tizen armv7l device image.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR arm)

if(NOT DEFINED TIZEN_SYSROOT OR TIZEN_SYSROOT STREQUAL "")
  if(DEFINED ENV{TIZEN_SYSROOT} AND NOT "$ENV{TIZEN_SYSROOT}" STREQUAL "")
    set(TIZEN_SYSROOT "$ENV{TIZEN_SYSROOT}")
  else()
    set(TIZEN_SYSROOT "${CMAKE_CURRENT_LIST_DIR}/../.work/sysroot-armv7l")
  endif()
endif()
set(TIZEN_SYSROOT "${TIZEN_SYSROOT}" CACHE PATH "Tizen armv7l overlay sysroot" FORCE)

if(NOT DEFINED TIZEN_GCC_BIN OR TIZEN_GCC_BIN STREQUAL "")
  if(DEFINED ENV{TIZEN_GCC_BIN} AND NOT "$ENV{TIZEN_GCC_BIN}" STREQUAL "")
    set(TIZEN_GCC_BIN "$ENV{TIZEN_GCC_BIN}")
  else()
    if(DEFINED ENV{TIZEN_STUDIO_HOME} AND NOT "$ENV{TIZEN_STUDIO_HOME}" STREQUAL "")
      set(TIZEN_GCC_BIN "$ENV{TIZEN_STUDIO_HOME}")
    else()
      set(TIZEN_GCC_BIN "$ENV{HOME}/tizen-studio")
    endif()
    string(APPEND TIZEN_GCC_BIN "/tools/arm-linux-gnueabi-gcc-14.2/bin")
  endif()
endif()

if(NOT EXISTS "${TIZEN_GCC_BIN}/arm-linux-gnueabi-g++")
  message(FATAL_ERROR "armv7l cross compiler not found: ${TIZEN_GCC_BIN}/arm-linux-gnueabi-g++. Set TIZEN_GCC_BIN to its directory or TIZEN_STUDIO_HOME to the Tizen Studio that has it.")
endif()
# CMake loads this file again, without the cache, to check the compiler.
list(APPEND CMAKE_TRY_COMPILE_PLATFORM_VARIABLES TIZEN_SYSROOT TIZEN_GCC_BIN)
set(CMAKE_C_COMPILER "${TIZEN_GCC_BIN}/arm-linux-gnueabi-gcc")
set(CMAKE_CXX_COMPILER "${TIZEN_GCC_BIN}/arm-linux-gnueabi-g++")

# Pin the ABI explicitly so a different toolchain default cannot silently
# produce hard-float objects that the softfp rootstrap cannot link.
# The Tizen Studio GCC embeds an unreadable build-host sysroot, so --sysroot
# must reach every compile/link line (including CMake's compiler checks).
set(TIZEN_ARM_FLAGS "--sysroot=${TIZEN_SYSROOT} -march=armv7-a -mfloat-abi=softfp -mfpu=vfpv3-d16 -mthumb")
set(CMAKE_C_FLAGS_INIT "${TIZEN_ARM_FLAGS}")
set(CMAKE_CXX_FLAGS_INIT "${TIZEN_ARM_FLAGS}")

set(CMAKE_SYSROOT "${TIZEN_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH "${TIZEN_SYSROOT}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Ensure pkg-config resolves strictly inside the overlay sysroot.
set(ENV{PKG_CONFIG_DIR} "")
set(ENV{PKG_CONFIG_LIBDIR} "${TIZEN_SYSROOT}/usr/lib/pkgconfig:${TIZEN_SYSROOT}/usr/share/pkgconfig")
set(ENV{PKG_CONFIG_SYSROOT_DIR} "${TIZEN_SYSROOT}")

# Transitive shared libs that exist only on the target image are resolved at
# runtime; direct symbols of our own targets stay strictly checked.
set(TIZEN_LINK_FLAGS
  "--sysroot=${TIZEN_SYSROOT} -Wl,--allow-shlib-undefined -Wl,--unresolved-symbols=ignore-in-shared-libs -Wl,-rpath-link=${TIZEN_SYSROOT}/usr/lib -Wl,-rpath-link=${TIZEN_SYSROOT}/lib")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${TIZEN_LINK_FLAGS}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${TIZEN_LINK_FLAGS}")
