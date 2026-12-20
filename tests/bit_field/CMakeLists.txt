project (bit_field)
if(TARGET Catch2::Catch2WithMain)
	add_executable (${PROJECT_NAME}	test.cpp)
	target_link_libraries (${PROJECT_NAME} LINK_PUBLIC scc-util Catch2::Catch2WithMain)
	# The aliasing defect this guards against only shows up with optimisation, so
	# build the test optimised in every configuration.
	target_compile_options(${PROJECT_NAME} PRIVATE -O2)
	catch_discover_tests(${PROJECT_NAME})
endif()
