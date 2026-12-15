project(util_regressions)

if(TARGET Catch2::Catch2WithMain)
    add_executable(${PROJECT_NAME} test.cpp)
    target_link_libraries(${PROJECT_NAME} PRIVATE scc-util Threads::Threads Catch2::Catch2WithMain)
    catch_discover_tests(${PROJECT_NAME})
endif()
