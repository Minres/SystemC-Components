cmake_minimum_required(VERSION 3.25)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${CMAKE_CURRENT_SOURCE_DIR}/cmake ${CMAKE_CURRENT_BINARY_DIR}) # project specific cmake dir
cmake_policy(SET CMP0077 NEW)

project(scc VERSION 2026.07 LANGUAGES CXX C)

option(USE_CWR_SYSTEMC "Use Synopsys Virtualizer SystemC" OFF)
option(USE_NCSC_SYSTEMC "Cadence Xcelium SystemC" OFF)
option(USE_NCSC_SYSTEMC3 "Cadence Xcelium SystemC version 3.0" OFF)
option(USE_LATEST_ACCELLERA_SYSTEMC "build against latest release of Accellera SystemC" OFF)
option(BUILD_SCC_DOCUMENTATION "Create and install the HTML based API documentation (requires Doxygen)" OFF)
option(FULL_TRACE_TYPE_LIST "Test for extended set of templated datatypes" OFF)
#Note: this needs to match the SystemC kernel build options
option(SC_WITH_PHASE_CALLBACKS "Whether SystemC is built with simulation phase callbacks" OFF)
option(SC_WITH_PHASE_CALLBACK_TRACING "whether SystemC was build with phase callbacks for tracing. It needs to match the SystemC build configuration" OFF)
set(SCC_ARCHIVE_DIR_MODIFIER "" CACHE STRING "additional directory levels to store static library archives")
set(SCC_LIBRARY_DIR_MODIFIER "" CACHE STRING "additional directory levels to store libraries")
option(WITH_SCP4SCC "adds SCP compatibility layer for SCC, cannot be used together with a copy of SCP" OFF)
option(ENABLE_CLANG_FORMAT "Enable clang-format targets" OFF)
option(WITHOUT_SCC_COMONENTS "Do not build scc components nodule" OFF)
option(WITHOUT_SCC_INTERFACES "Do not build scc components nodule" OFF)

include(Common)

if(CMAKE_PROJECT_NAME STREQUAL "scc")
    message(STATUS "Building SCC in standalone mode")
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)

    include(GNUInstallDirs)

    if(APPLE)
        # From systemc CMakeLists.txt: "It's OK that _sc_main, __sanitizer_start_switch_fiber, and
        # __sanitizer_finish_switch_fiber are undefined symbols."
        set(CMAKE_EXE_LINKER_FLAGS "-Wl,-U,_sc_main,-U,___sanitizer_start_switch_fiber,-U,___sanitizer_finish_switch_fiber" CACHE INTERNAL "" FORCE)
    endif(APPLE)
    set(Boost_NO_BOOST_CMAKE ON) #  Don't do a find_package in config mode before searching for a regular boost install.
    option(ENABLE_CLANG_TIDY "Add clang-tidy automatically to builds" OFF)
    option(BUILD_SCC_LIB_ONLY "Build only the library (no examples, no tests)" OFF)
    option(INSTALL_DEPENDENCIES "Should dependencies be installed when installing SCC" OFF)
    option(NCSC_LINK_CHECK "If NCSC is used, check if the libraries veing built link in an example" OFF)

    set(CLANG_FORMAT_EXCLUDE_PATTERNS "third_party" "build" ".direnv" ".git" ".github" ".vscode")
    if(ENABLE_CLANG_FORMAT)
        find_package(ClangFormat)
    endif()
else()
    option(BUILD_SCC_LIB_ONLY "Build only the library (no examples" ON)
    set(CLANG_FORMAT_EXCLUDE_PATTERNS ${CLANG_FORMAT_EXCLUDE_PATTERNS} "/third_party/" PARENT_SCOPE)
endif()

set(SCC_CMAKE_CONFIG_DIR ${CMAKE_INSTALL_LIBDIR}/cmake/scc)
if(BUILD_SCC_LIB_ONLY)
    message(STATUS "SCC: Building only library")
else()
    message(STATUS "SCC: Building library, tests, and examples")
endif()
###############################################################################
# build the SCC
###############################################################################
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES "clang-tidy" PATHS /usr/bin)
    if(CLANG_TIDY_EXE)
        message(STATUS "clang-tidy found: ${CLANG_TIDY_EXE}")
        set(CLANG_TIDY_CHECKS "-*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-avoid-bind.PermissiveParameterList")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-loop-convert.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-make-shared.")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-make-unique.")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-pass-by-value.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-raw-string-literal.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-replace-auto-ptr.IncludeStyle")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-replace-disallow-copy-and-assign-macro.MacroName")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-replace-random-shuffle.IncludeStyle")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-auto.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-bool-literals.IgnoreMacros")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-default-member-init.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-emplace.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-equals-default.IgnoreMacros")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-equals-delete.IgnoreMacros")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-nodiscard.ReplacementString")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-noexcept.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-nullptr.NullMacros")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-override.*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-transparent-functors.SafeMode")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},modernize-use-using.IgnoreMacros")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},cppcoreguidelines-explicit-virtual-functions.IgnoreDestructors")
        #set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},cppcoreguidelines-*")
        set(CLANG_TIDY_CHECKS "${CLANG_TIDY_CHECKS},clang-diagnostic-*,clang-analyzer-*")
        set(DO_CLANG_TIDY "${CLANG_TIDY_EXE};-checks=${CLANG_TIDY_CHECKS};-header-filter='${CMAKE_SOURCE_DIR}/*';-fix"
            CACHE STRING "" FORCE)
    else()
        message(AUTHOR_WARNING "clang-tidy not found!")
        set(CMAKE_CXX_CLANG_TIDY "" CACHE STRING "" FORCE) # delete it
    endif()
endif()

find_package(Boost REQUIRED QUIET COMPONENTS date_time) # header only libraries must not be added here
find_package(Boost QUIET COMPONENTS stacktrace_backtrace)
find_package(fmt REQUIRED)
find_package(spdlog REQUIRED)
find_package(yaml-cpp REQUIRED)
find_package(elfio QUIET)
find_package(Threads REQUIRED)
find_package(lz4 QUIET)
find_package(ZLIB QUIET)
find_package(BZip2 QUIET)
find_package(zstd QUIET)
find_package(LibLZMA QUIET)

if(NOT ${lz4_FOUND})
    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(LIBLZ4 QUIET IMPORTED_TARGET liblz4)
        if(LIBLZ4_FOUND)
            add_library(lz4::lz4 ALIAS PkgConfig::LIBLZ4)
        endif()
    endif()
endif()
find_package(Catch2 QUIET)

if(MSVC)
    add_compile_options(/vmg /MP /W3 /wd4244 /wd4267 /wd4996 -DNOMINMAX /EHsc)
    link_directories(${Boost_LIBRARY_DIRS})
endif()
if(USE_LATEST_ACCELLERA_SYSTEMC)
    include(FetchContent)
    FetchContent_Declare(
        systemc
        GIT_REPOSITORY https://github.com/accellera-official/systemc.git
        GIT_TAG 3.0.2
        GIT_SHALLOW TRUE
        OVERRIDE_FIND_PACKAGE
    )
    FetchContent_MakeAvailable(systemc)
    find_package(SystemCLanguage QUIET)

    # set(SystemC_FOUND TRUE)
    # set(SystemC_LIBRARIES SystemC::systemc)
    # get_target_property(SystemC_INCLUDE_DIRS SystemC::systemc INTERFACE_INCLUDE_DIRECTORIES)
else()
    include(SystemCPackage)
endif()

include(CheckSymbolExists)
# Check for function getenv()
check_symbol_exists(getenv "stdlib.h" HAVE_GETENV)

if(NOT TARGET lz4::lz4)
    message(STATUS "${PROJECT_NAME}: using built-in version of lz4")
    add_subdirectory(third_party/lz4-1.9.4)
endif()

###############################################################################
# subdirectories
###############################################################################
add_subdirectory(src/common)
if(SystemC_FOUND)
    enable_testing()

    if(NOT WITHOUT_SCC_INTERFACES)
        add_subdirectory(src/interfaces)
    endif()
    if(NOT WITHOUT_SCC_COMPONENTS)
        add_subdirectory(src/components)
    endif()
    add_subdirectory(src/sysc)
    add_subdirectory(third_party)
    if(NOT BUILD_SCC_LIB_ONLY AND NOT (USE_NCSC_SYSTEMC OR USE_NCSC_SYSTEMC3))
        if(NOT (DEFINED CMAKE_CXX_CLANG_TIDY OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang"))
            add_subdirectory(examples)
        endif()
        if(Catch2_FOUND)
            message(STATUS "SCC: Including Catch2 based tests")
            include(Catch)
            set(WITH_SCP4SCC ON)
            add_subdirectory(tests)
        endif()
    elseif(USE_NCSC_SYSTEMC OR USE_NCSC_SYSTEMC3 AND NCSC_LINK_CHECK)
        add_subdirectory(examples/transaction_recording)
    endif()

    # Define the scc library
    add_library(scc INTERFACE)
    add_library(scc::scc ALIAS scc)
    if(HAVE_GETENV)
        target_compile_definitions(scc INTERFACE HAVE_GETENV)
    endif()

    target_include_directories(scc INTERFACE
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    if(TARGET Boost::date_time)
        target_link_libraries(scc INTERFACE Boost::date_time)
    else()
        target_include_directories(scc INTERFACE ${Boost_INCLUDE_DIRS})
        target_link_libraries(scc INTERFACE ${Boost_datetime_LIBRARY})
    endif()
    target_link_libraries(scc INTERFACE scc-util scc-sysc scv-tr)
    if(NOT WITHOUT_SCC_COMPONENTS)
        target_link_libraries(scc INTERFACE components)
    endif()
    if(NOT WITHOUT_SCC_INTERFACES)
        target_link_libraries(scc INTERFACE scc-interfaces)
    endif()
    set_target_properties(scc PROPERTIES
        PUBLIC_HEADER ${CMAKE_CURRENT_SOURCE_DIR}/src/scc.h
    )

    include(Versioning)
    scc_configure_version(
        TARGET scc
        NAMESPACE SCC
        OUTPUT_HEADER ${CMAKE_BINARY_DIR}/generated/scc_ver.h
        ABI_VERSION 5
        USE_GIT
        # RELEASE_ENFORCE_TAG
        REPRODUCIBLE
        INSTALL_HEADER
    )

    if(${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
        add_library(scc-shared SHARED $<TARGET_OBJECTS:scc-util>
            $<TARGET_OBJECTS:scc-sysc>
            $<TARGET_OBJECTS:scc-interfaces>
            $<TARGET_OBJECTS:scv-tr>
            $<TARGET_OBJECTS:tlm-interfaces>
        )
        target_include_directories(scc-shared INTERFACE $<TARGET_PROPERTY:scc-util,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scc-sysc,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scc-interfaces,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scv-tr,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:tlm-interfaces,INTERFACE_INCLUDE_DIRECTORIES>
        )
        set_target_properties(scc-shared PROPERTIES CXX_VISIBILITY_PRESET hidden)
        target_link_libraries(scc-shared PUBLIC $<TARGET_PROPERTY:scc-util,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scc-sysc,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scc-interfaces,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scv-tr,LINK_LIBRARIES>
            $<TARGET_PROPERTY:tlm-interfaces,LINK_LIBRARIES>
        )
        if(TARGET Boost::stacktrace_backtrace)
            target_link_libraries(scc-shared PUBLIC Boost::stacktrace_backtrace dl)
        endif()
        add_library(scc::scc-shared ALIAS scc-shared)

        add_library(scc-static $<TARGET_OBJECTS:scc-util>
            $<TARGET_OBJECTS:scc-sysc>
            $<TARGET_OBJECTS:scc-interfaces>
            $<TARGET_OBJECTS:scv-tr>
            $<TARGET_OBJECTS:tlm-interfaces>
        )
        target_include_directories(scc-static INTERFACE $<TARGET_PROPERTY:scc-util,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scc-sysc,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scc-interfaces,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:scv-tr,INTERFACE_INCLUDE_DIRECTORIES>
            $<TARGET_PROPERTY:tlm-interfaces,INTERFACE_INCLUDE_DIRECTORIES>
        )
        target_link_libraries(scc-static PUBLIC $<TARGET_PROPERTY:scc-util,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scc-sysc,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scc-interfaces,LINK_LIBRARIES>
            $<TARGET_PROPERTY:scv-tr,LINK_LIBRARIES>
            $<TARGET_PROPERTY:tlm-interfaces,LINK_LIBRARIES>
        )
        add_library(scc::scc-static ALIAS scc-static)
    endif()

    install(TARGETS scc
        EXPORT scc-targets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}${SCC_ARCHIVE_DIR_MODIFIER}
        PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    )
    install(EXPORT scc-targets
        FILE scc-targets.cmake
        DESTINATION ${SCC_CMAKE_CONFIG_DIR}
        NAMESPACE scc::
    )
    if(${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
        install(TARGETS scc-shared
            EXPORT scc-shared-targets
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}${SCC_ARCHIVE_DIR_MODIFIER}
            PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        )
        install(EXPORT scc-shared-targets
            FILE scc-shared-targets.cmake
            DESTINATION ${SCC_CMAKE_CONFIG_DIR}
            NAMESPACE scc::
        )
        install(TARGETS scc-static
            EXPORT scc-static-targets
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}${SCC_ARCHIVE_DIR_MODIFIER}
            PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
        )
        install(EXPORT scc-static-targets
            FILE scc-static-targets.cmake
            DESTINATION ${SCC_CMAKE_CONFIG_DIR}
            NAMESPACE scc::
        )
    endif()
    include(CMakePackageConfigHelpers)
    write_basic_package_version_file(
        ${CMAKE_CURRENT_BINARY_DIR}/scc-config-version.cmake
        VERSION ${PROJECT_VERSION}
        COMPATIBILITY AnyNewerVersion
    )

    if(USE_NCSC_SYSTEMC3)
        set(SCC_SYSTEMC_DEP "set(USE_NCSC_SYSTEMC ON)\nset(USE_NCSC_SYSTEMC3 ON)\nfind_dependency(XMSystemC)\n")
    elseif(USE_NCSC_SYSTEMC)
        set(SCC_SYSTEMC_DEP "set(USE_NCSC_SYSTEMC ON)\nfind_dependency(XMSystemC)\n")
    elseif(USE_CWR_SYSTEMC)
        set(SCC_SYSTEMC_DEP "find_dependency(SLSSystemC)\n")
    elseif(USE_VCS_SYSTEMC)
        set(SCC_SYSTEMC_DEP "find_dependency(VCSSystemC)\n")
    elseif(USE_MTI_SYSTEMC)
        set(SCC_SYSTEMC_DEP "find_dependency(MTISystemC)\n")
    else()
        set(SCC_SYSTEMC_DEP "find_dependency(SystemCLanguage)\n")
    endif()

    set(SCC_OPTIONAL_DEPS "")
    if(TARGET components)
        get_target_property(_scc_components_deps components INTERFACE_LINK_LIBRARIES)
        if("flatbuffers::flatbuffers" IN_LIST _scc_components_deps)
            string(APPEND SCC_OPTIONAL_DEPS "find_dependency(flatbuffers CONFIG)\n")
        endif()
    endif()
    if(TARGET ZLIB::ZLIB)
        string(APPEND SCC_OPTIONAL_DEPS "find_dependency(ZLIB)\n")
    endif()
    if(TARGET BZip2::BZip2)
        string(APPEND SCC_OPTIONAL_DEPS "find_dependency(BZip2)\n")
    endif()
    if(TARGET LibLZMA::LibLZMA)
        string(APPEND SCC_OPTIONAL_DEPS "find_dependency(LibLZMA)\n")
    endif()
    if(TARGET zstd::libzstd_static)
        string(APPEND SCC_OPTIONAL_DEPS "find_dependency(zstd CONFIG)\n")
    endif()

    configure_package_config_file(
        ${CMAKE_CURRENT_LIST_DIR}/cmake/scc-config.cmake.in
        ${CMAKE_CURRENT_BINARY_DIR}/scc-config.cmake
        INSTALL_DESTINATION ${SCC_CMAKE_CONFIG_DIR}
    )

    install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/scc-config.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/scc-config-version.cmake
        DESTINATION ${SCC_CMAKE_CONFIG_DIR})
else()
    add_subdirectory(third_party)
endif()
if(BUILD_SCC_DOCUMENTATION)
    get_property(GENERATORS_FOLDER GLOBAL PROPERTY CONAN_GENERATORS_FOLDER)
    if(EXISTS "${GENERATORS_FOLDER}/conan_toolchain.cmake")
        include(${GENERATORS_FOLDER}/conan_toolchain.cmake)
    endif()
    add_subdirectory(doc)
endif()
###############################################################################
# install dependend libs
###############################################################################
install(DIRECTORY contrib/pysysc contrib/d3-hwschematic
    DESTINATION share
    PATTERN ".gitignore" EXCLUDE
    PATTERN "PySysC_SCC.egg*" EXCLUDE
    PATTERN "build" EXCLUDE
)
install(DIRECTORY cmake
    DESTINATION share
)
if(CMAKE_PROJECT_NAME STREQUAL "scc")
    if(INSTALL_DEPENDENCIES)
        install(CODE "set(CMAKE_INSTALL_LIBDIR \"${CMAKE_INSTALL_LIBDIR}\")")
        install(CODE [[    
          file(GET_RUNTIME_DEPENDENCIES
            LIBRARIES $<TARGET_FILE:scc-sysc>
            RESOLVED_DEPENDENCIES_VAR _r_deps
            UNRESOLVED_DEPENDENCIES_VAR _u_deps
            CONFLICTING_DEPENDENCIES_PREFIX _c_deps
          )
          foreach(_file ${_c_deps_FILENAMES})
                set(FLIST ${_c_deps_${_file}})
                list(LENGTH FLIST LIST_LEN)
                list(GET FLIST -1 FNAME)
                message(STATUS "Conflicting files for ${_file} are ${_c_deps_${_file}}, using ${FNAME}")
                list(APPEND _r_deps ${FNAME})
          endforeach()
          foreach(_file ${_r_deps})
            if(${_file} MATCHES "libz" OR NOT (${_file} MATCHES "^/lib")) # don't copy system libraries except libz
                file(INSTALL
                  DESTINATION ${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_LIBDIR}
                  TYPE SHARED_LIBRARY
                  FOLLOW_SYMLINK_CHAIN
                  PERMISSIONS OWNER_WRITE OWNER_READ GROUP_READ WORLD_READ
                  FILES "${_file}"
                )
            endif()
          endforeach()
          list(LENGTH _u_deps _u_length)
          if("${_u_length}" GREATER 0)
            message(WARNING "Unresolved dependencies detected: '${_u_deps}'!")
          endif()
        ]])
    endif()
endif()
