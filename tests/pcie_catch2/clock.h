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

#ifndef SCC_PCIE_GENERIC_CLOCK_H
#define SCC_PCIE_GENERIC_CLOCK_H

#include <cci_configuration>
#include <cstdint>
#include <systemc>
#include <tlm>

namespace scc {

class clock : public sc_core::sc_module {
public:
    cci::cci_param<std::uint64_t> hz;
    sc_core::sc_signal<sc_core::sc_time> clk;

    clock() = delete;

    clock(const clock&) = delete;

    clock(const sc_core::sc_module_name& nm, std::uint64_t init_hz)
    : sc_core::sc_module(nm)
    , hz("hz", init_hz)
    , clk("clk", hz.get_value() ? sc_core::sc_time(1.0 / hz.get_value(), sc_core::SC_SEC) : sc_core::SC_ZERO_TIME) {}

    virtual ~clock() = default;

    const char* kind() const override { return "scc::generic::clock"; }
};

} // namespace scc

#endif
