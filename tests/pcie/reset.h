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
namespace generic {

class reset : public sc_core::sc_module {
public:
    cci::cci_param<bool> state;

    // Unlimited fanout; write() delivers each transition to every bound target.
    ::tlm::scc::signal_initiator_mixin<::tlm::scc::tlm_signal_initiator_socket<bool, ::tlm::scc::tlm_signal_baseprotocol_types<bool>, 0>>
        rst;

    void write(bool value);
    void pulse();

    reset() = delete;
    reset(const sc_core::sc_module_name& nm, bool init_state = false);
    virtual ~reset();
    const char* kind() const override { return "scc::generic::reset"; }

private:
    bool m_current_state = false;

protected:
    virtual void end_of_elaboration() override;
};

} // namespace generic
} // namespace scc

#endif
