project(async_thread)

add_executable(${PROJECT_NAME} test.cpp)
target_link_libraries(${PROJECT_NAME} PRIVATE scc::scc Catch2::Catch2 Threads::Threads)
catch_discover_tests(${PROJECT_NAME})
