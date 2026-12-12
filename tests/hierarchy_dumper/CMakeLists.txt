project(hierarchy_dumper)

add_executable(${PROJECT_NAME}
    test.cpp
    ${test_util_SOURCE_DIR}/sc_main.cpp
)
target_link_libraries(${PROJECT_NAME} PRIVATE test_util RapidJSON::RapidJSON)

if(NOT THREAD_SANITIZER)
    catch_discover_tests(${PROJECT_NAME})
endif()
