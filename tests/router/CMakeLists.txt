project(router_unit)

# Match the nu_router suite's factory and SystemC/Catch2 entry point.
foreach(architecture IN ITEMS lt lt64 crossbar xbar_lat hub)
    set(test_target router_unit_${architecture})
    if(architecture MATCHES "^lt")
        set(test_source router_test.cpp)
    else()
        set(test_source at_test.cpp)
    endif()
    if(architecture STREQUAL "lt")
        set(bus_width 0)
    else()
        set(bus_width 64)
    endif()
    add_executable(${test_target} ${test_source} ${test_util_SOURCE_DIR}/sc_main.cpp)
    target_link_libraries(${test_target} PRIVATE scc::components test_util)
    target_compile_definitions(${test_target} PRIVATE ROUTER_${architecture} ROUTER_TEST_WIDTH=${bus_width} NO_ELAB)
    if(NOT THREAD_SANITIZER)
        catch_discover_tests(${test_target}
            TEST_PREFIX "${test_target}::"
            PROPERTIES TIMEOUT 20 LABELS router)
    endif()
endforeach()
