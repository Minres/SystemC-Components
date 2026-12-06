// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

#include "register_map.h"

namespace scc::pcie::details {

void register_map::reset() {
    for(auto& [_, reg] : m_entries)
        reg.reset();
}

unsigned int register_map::receive(tlm::tlm_generic_payload& tx, bool debug, bool swap, sc_core::sc_time& delay,
                                   const std::function<void()>& sync) {
    const std::uint64_t address = tx.get_address();
    const auto length = tx.get_data_length();
    if(!tx.get_data_ptr() || !length || address > U64_MAX - (length - 1)) {
        tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        return 0;
    }
    if(!tx.is_read() && !tx.is_write()) {
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        return 0;
    }
    unsigned int transferred = 0;
    const auto end = address + length - 1;
    for(auto& [base, reg] : m_entries) {
        if(base > end)
            break;
        const auto reg_end = base + reg.resource->size() - 1;
        if(reg_end < address)
            continue;
        tx.set_dmi_allowed(false);
        if(!debug && !(reg.access & (tx.is_read() ? ::pci::PCI_ACCESS_READ : ::pci::PCI_ACCESS_WRITE))) {
            tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
            return transferred;
        }
        if(!debug && (tx.is_read() ? reg.sync_read : reg.sync_write) && sync)
            sync();
        const auto start = std::max(address, base);
        const auto count = std::min(end, reg_end) - start + 1;
        if(!reg.transfer(tx.is_write(), debug, swap, tx.get_data_ptr() + start - address, start - base, count, delay)) {
            tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
            return transferred;
        }
        transferred += count;
    }
    if(transferred)
        tx.set_response_status(tlm::TLM_OK_RESPONSE);
    return transferred;
}

} // namespace scc::pcie::details
