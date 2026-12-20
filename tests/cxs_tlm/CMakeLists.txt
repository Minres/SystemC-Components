project(cxs_tlm)
add_executable(${PROJECT_NAME}
    csx_packet_test.cpp
    ${test_util_SOURCE_DIR}/sc_main.cpp
)
target_link_libraries(${PROJECT_NAME} PUBLIC scc::interfaces test_util)

if(NOT THREAD_SANITIZER)
    catch_discover_tests(${PROJECT_NAME})
endif()

add_executable(cxs_lwtr_test
    cxs_lwtr_test.cpp
    ${test_util_SOURCE_DIR}/sc_main.cpp
)
target_link_libraries(cxs_lwtr_test PUBLIC scc::interfaces test_util)
if(NOT THREAD_SANITIZER)
    catch_discover_tests(cxs_lwtr_test)
endif()
