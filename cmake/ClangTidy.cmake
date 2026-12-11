include_guard(GLOBAL)

# Add an explicit fix target for the same libraries checked during normal builds.
function(scc_add_clang_tidy_fix_target)
    set(_sources)
    foreach(_target IN LISTS ARGN)
        if(NOT TARGET ${_target})
            continue()
        endif()
        get_target_property(_target_sources ${_target} SOURCES)
        get_target_property(_source_dir ${_target} SOURCE_DIR)
        foreach(_source IN LISTS _target_sources)
            if(_source MATCHES "\\.(cpp|cxx|cc|C)$")
                cmake_path(ABSOLUTE_PATH _source BASE_DIRECTORY "${_source_dir}" NORMALIZE OUTPUT_VARIABLE _absolute_source)
                list(APPEND _sources "${_absolute_source}")
            endif()
        endforeach()
    endforeach()
    list(REMOVE_DUPLICATES _sources)
    if(NOT _sources)
        return()
    endif()

    set(_target_name clang-tidy-fix)
    if(NOT CMAKE_PROJECT_NAME STREQUAL PROJECT_NAME)
        string(APPEND _target_name "-${PROJECT_NAME}")
    endif()

    # One invocation avoids concurrent writes to shared headers. The subsequent
    # normal build enforces warnings-as-errors after available edits are applied.
    add_custom_target(${_target_name}
        COMMAND "${CLANG_TIDY_EXE}" -p "${CMAKE_BINARY_DIR}" --fix "--warnings-as-errors=-*" ${_sources}
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        COMMENT "Applying clang-tidy fixes to SCC library sources and included headers"
        VERBATIM
        USES_TERMINAL
    )
endfunction()
