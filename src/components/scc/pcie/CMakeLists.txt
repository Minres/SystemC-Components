# SPDX-License-Identifier: Apache-2.0
# Copyright 2026 MINRES Technologies GmbH

# PCIe models extracted from VCML; no VCML headers or libraries are used.
# The PCI protocol is provided independently by scc-interfaces.

add_library(scc-pcie
    details/component.cpp
    details/register_map.cpp
    details/types.cpp
    device.cpp
    host.cpp
    messages.cpp
    details/tlm_dmi_cache.cpp
    details/tlm_exmon.cpp
    details/tlm_sbi.cpp
)
add_library(scc::pcie ALIAS scc-pcie)
set_target_properties(scc-pcie PROPERTIES EXPORT_NAME pcie)
target_compile_features(scc-pcie PUBLIC cxx_std_17)
target_compile_definitions(scc-pcie PUBLIC SC_INCLUDE_DYNAMIC_PROCESSES)
target_include_directories(scc-pcie PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../..>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_link_libraries(scc-pcie PUBLIC scc-sysc scc-interfaces)
install(TARGETS scc-pcie COMPONENT components EXPORT components-targets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}${SCC_ARCHIVE_DIR_MODIFIER}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}${SCC_LIBRARY_DIR_MODIFIER}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES LICENSE README.md DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/scc/pcie)
