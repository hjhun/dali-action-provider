# Helper macro to invoke actionc via scripts/gen_actions.py at configure/build time.
find_package(Python3 COMPONENTS Interpreter REQUIRED)

set(ACTION_CATALOG_DIR "/home/hjhun/samba/agent/workspace/tizen-action/default-actions"
    CACHE PATH "Path to tizen-action default-actions catalog")

function(dali_action_codegen TARGET_NAME)
  cmake_parse_arguments(ARG "" "CATEGORY;OUTPUT_DIR;BASENAME;SCRATCH_DIR" "EXCLUDE_ACTIONS" ${ARGN})
  if(NOT ARG_CATEGORY OR NOT ARG_OUTPUT_DIR OR NOT ARG_BASENAME)
    message(FATAL_ERROR "dali_action_codegen requires CATEGORY, OUTPUT_DIR, BASENAME")
  endif()

  set(_GEN_HEADER "${ARG_OUTPUT_DIR}/${ARG_BASENAME}.h")
  set(_GEN_SOURCE "${ARG_OUTPUT_DIR}/${ARG_BASENAME}.cc")

  set(_CMD
    ${Python3_EXECUTABLE}
    "${CMAKE_SOURCE_DIR}/scripts/gen_actions.py"
    --catalog-dir "${ACTION_CATALOG_DIR}"
    --category "${ARG_CATEGORY}"
    --output "${ARG_OUTPUT_DIR}/${ARG_BASENAME}"
  )
  if(ARG_SCRATCH_DIR)
    list(APPEND _CMD --scratch-dir "${ARG_SCRATCH_DIR}")
  endif()
  foreach(_ex ${ARG_EXCLUDE_ACTIONS})
    list(APPEND _CMD --exclude-action "${_ex}")
  endforeach()

  add_custom_command(
    OUTPUT "${_GEN_HEADER}" "${_GEN_SOURCE}"
    COMMAND ${_CMD}
    COMMENT "Generating C++ action stub for ${ARG_CATEGORY} (${ARG_BASENAME})"
    VERBATIM
  )
  add_custom_target(${TARGET_NAME} DEPENDS "${_GEN_HEADER}" "${_GEN_SOURCE}")
endfunction()
