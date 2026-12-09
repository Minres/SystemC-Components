project(pcie)

add_executable(${PROJECT_NAME}
    pcie_test.cpp
    messages_test.cpp
    register_target.cpp
    ${test_util_SOURCE_DIR}/sc_main.cpp
)
target_link_libraries(${PROJECT_NAME} PRIVATE scc::components test_util)

if(NOT THREAD_SANITIZER)
    catch_discover_tests(${PROJECT_NAME}
        TEST_PREFIX "pcie: "
        PROPERTIES TIMEOUT 30 LABELS pcie
    )
endif()
