project(nu_router_unit)

# Use the existing router tests' factory and SystemC/Catch2 entry point.
foreach(architecture IN ITEMS lt crossbar xbar_lat hub)
    set(test_target nu_router_unit_${architecture})
    if(architecture STREQUAL "lt")
        set(test_source nu_router_test.cpp)
    else()
        set(test_source at_test.cpp)
    endif()
    add_executable(${test_target} ${test_source} ${test_util_SOURCE_DIR}/sc_main.cpp)
    target_link_libraries(${test_target} PRIVATE scc::components test_util)
    target_compile_definitions(${test_target} PRIVATE NU_ROUTER_${architecture} NO_ELAB)
    if(NOT THREAD_SANITIZER)
        catch_discover_tests(${test_target}
            TEST_PREFIX "${test_target}::"
            PROPERTIES TIMEOUT 20 LABELS nu_router)
    endif()
endforeach()
