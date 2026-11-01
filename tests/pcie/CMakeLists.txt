find_package(GTest QUIET)
if(NOT TARGET GTest::gtest)
    include(FetchContent)
    FetchContent_Declare(scc_pcie_googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.17.0
    )
    FetchContent_MakeAvailable(scc_pcie_googletest)
endif()
add_executable(scc-pcie-device-test
    pcie_device.cpp
    main.cpp
    clock.cpp
    reset.cpp
)
target_link_libraries(scc-pcie-device-test PRIVATE scc::components GTest::gtest)
add_test(NAME scc-pcie-device COMMAND scc-pcie-device-test)
set_tests_properties(scc-pcie-device PROPERTIES TIMEOUT 30)
