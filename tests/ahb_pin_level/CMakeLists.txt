project(ahb_pin_level)

add_executable(${PROJECT_NAME}
    bus_test.cpp
    ${test_util_SOURCE_DIR}/sc_main.cpp
)
target_link_libraries(${PROJECT_NAME} PUBLIC test_util)
target_compile_definitions(${PROJECT_NAME} PRIVATE NO_ELAB)
if(NOT THREAD_SANITIZER)
    catch_discover_tests(${PROJECT_NAME})
endif()
