// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#include "component.h"
#include <thread>

namespace scc::pcie::details {
namespace {
const std::thread::id kernel_thread = std::this_thread::get_id();
}

bool component::is_thread() const {
    if(std::this_thread::get_id() != kernel_thread)
        return false;
    const auto process = sc_core::sc_get_current_process_handle();
    return process.valid() && process.proc_kind() == sc_core::SC_THREAD_PROC_;
}

component::component(const sc_core::sc_module_name& name)
: sc_core::sc_module(name)
, m_clkrst_ev("clkrst_ev")
, clk("clk")
, rst("rst") {
    SC_METHOD(clock_changed);
    sensitive << clk;
    rst.register_nb_transport([this](::tlm::scc::tlm_signal_gp<bool>& tx, ::tlm::tlm_phase&, sc_core::sc_time&) {
        if(m_reset_active != tx.get_value()) {
            m_reset_active = tx.get_value();
            if(m_reset_active)
                reset();
            m_clkrst_ev.notify(sc_core::SC_ZERO_TIME);
        }
        return ::tlm::TLM_COMPLETED;
    });
}

void component::wait_clock_reset() {
    if(is_thread())
        while(clk.read() == sc_core::SC_ZERO_TIME || m_reset_active)
            wait(m_clkrst_ev);
}

void component::wait_clock_cycle() {
    wait_clock_reset();
    wait(clock_cycle());
}

void component::clock_changed() {
    const auto period = clk.read();
    if(period != m_clock_period) {
        const auto previous = m_clock_period;
        m_clock_period = period;
        handle_clock_update(previous, period);
        m_clkrst_ev.notify(sc_core::SC_ZERO_TIME);
    }
}

} // namespace scc::pcie::details
