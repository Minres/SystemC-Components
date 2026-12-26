// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#ifndef SCC_PCIE_DETAILS_COMPONENT_H
#define SCC_PCIE_DETAILS_COMPONENT_H

#include <cstdint>
#include <systemc>
#include <tlm/scc/signal_target_mixin.h>

namespace scc::pcie::details {

/** Shared clock-period and reset inputs for PCIe modules. Transport, registers
 * and DMI belong to the models that use them. */
class component : public sc_core::sc_module {
public:
    sc_core::sc_in<sc_core::sc_time> clk;
    tlm::scc::tlm_signal_bool_in rst;

#if IEEE_1666_SYSTEMC < 202301L
    SC_HAS_PROCESS(component);
#endif
    explicit component(const sc_core::sc_module_name& name);
    const char* kind() const override { return "scc::pcie::details::component"; }
    virtual void reset() {}

    bool clock_reset_active() const { return m_reset_active; }
    void wait_clock_reset();
    void wait_clock_cycle();
    sc_core::sc_time clock_cycle() const { return clk.read(); }
    sc_core::sc_time clock_cycles(std::size_t n) const { return clock_cycle() * n; }
    std::uint64_t clock_hz() const {
        const auto period = clock_cycle();
        return period == sc_core::SC_ZERO_TIME ? 0 : static_cast<std::uint64_t>(1.0 / period.to_seconds() + 0.5);
    }

protected:
    sc_core::sc_event m_clkrst_ev;
    bool m_reset_active = false;
    sc_core::sc_time m_clock_period = sc_core::SC_ZERO_TIME;
    void clock_changed();

    bool is_thread() const;
    virtual void handle_clock_update(const sc_core::sc_time&, const sc_core::sc_time&) {}
};

} // namespace scc::pcie::details

#endif
