// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 * This work is licensed under the terms described in the LICENSE file found  *
 * alongside this extraction in scc/pcie/LICENSE.                                 *
 *                                                                            *
 ******************************************************************************/

#include "clock.h"

namespace scc {
namespace generic {

clock::clock(const sc_core::sc_module_name& nm, std::uint64_t init_hz)
: sc_core::sc_module(nm)
, hz("hz", init_hz)
, clk("clk", hz.get_value() ? sc_core::sc_time(1.0 / hz.get_value(), sc_core::SC_SEC) : sc_core::SC_ZERO_TIME) {}

clock::~clock() {
    // nothing to do
}

} // namespace generic
} // namespace scc
