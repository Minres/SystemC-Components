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

#ifndef SCC_PCIE_GENERIC_RESET_H
#define SCC_PCIE_GENERIC_RESET_H

#include "scc/pcie/details/types.h"
#include <systemc>
#include <tlm>

#include <tlm/scc/signal_initiator_mixin.h>

namespace scc {

class reset : public sc_core::sc_module {
public:
    cci::cci_param<bool> state;

    // Unlimited fanout; write() delivers each transition to every bound target.
    tlm::scc::signal_initiator_mixin<::tlm::scc::tlm_signal_initiator_socket<bool, ::tlm::scc::tlm_signal_baseprotocol_types<bool>, 0>> rst;

    void write(bool value) {
        if(value == m_current_state)
            return;
        m_current_state = value;
        auto* tx = ::tlm::scc::tlm_signal_gp<bool>::create();
        tx->acquire();
        tx->set_command(::tlm::TLM_WRITE_COMMAND);
        tx->set_value(value);
        auto& port = rst.get_base_port();
        for(int i = 0; i < port.size(); ++i) {
            ::tlm::tlm_phase phase = ::tlm::BEGIN_REQ;
            sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
            port.get_interface(i)->nb_transport_fw(*tx, phase, delay);
        }
        tx->release();
    }

    void pulse() {
        const bool previous = m_current_state;
        write(!previous);
        write(previous);
    }

    reset() = delete;
    reset(const sc_core::sc_module_name& nm, bool init_state = false)
    : sc_core::sc_module(nm)
    , state("state", init_state)
    , rst("rst") {}

    virtual ~reset() = default;
    const char* kind() const override { return "scc::generic::reset"; }

private:
    bool m_current_state = false;

protected:
    virtual void end_of_elaboration() override {
        pulse();
        write(state);
    }
};

} // namespace scc

#endif
