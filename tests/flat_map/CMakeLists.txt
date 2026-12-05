# Catch2 v3 requires C++14. Keep a separate compile-only check for the header's
# C++11 compatibility, without linking Catch2 or SCC's dependencies into it.
add_library(flat_map_cpp11 OBJECT cpp11_compile.cpp)
target_include_directories(flat_map_cpp11 PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/common)
set_target_properties(flat_map_cpp11 PROPERTIES
    CXX_STANDARD 11
    CXX_STANDARD_REQUIRED YES
    CXX_EXTENSIONS NO)
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(flat_map_cpp11 PRIVATE -pedantic-errors)
endif()

if(TARGET Catch2::Catch2WithMain)
    add_executable(flat_map test.cpp)
    target_include_directories(flat_map PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../src/common)
    target_link_libraries(flat_map PRIVATE Catch2::Catch2WithMain)
    set_target_properties(flat_map PROPERTIES
        CXX_STANDARD 14
        CXX_STANDARD_REQUIRED YES
        CXX_EXTENSIONS NO)
    add_dependencies(flat_map flat_map_cpp11)
    catch_discover_tests(flat_map)
endif()
