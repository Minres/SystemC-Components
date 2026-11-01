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

#include "reset.h"

namespace scc {
namespace generic {

reset::reset(const sc_core::sc_module_name& nm, bool init_state)
: sc_core::sc_module(nm)
, state("state", init_state)
, rst("rst") {}

reset::~reset() {
    // nothing to do
}

void reset::write(bool value) {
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

void reset::pulse() {
    const bool previous = m_current_state;
    write(!previous);
    write(previous);
}

void reset::end_of_elaboration() {
    pulse();
    write(state);
}

} // namespace generic
} // namespace scc
