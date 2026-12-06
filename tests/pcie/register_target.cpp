// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

#include "register_target.h"

namespace pcie_test_support {
using namespace scc::pcie::details;

register_target::register_target(const sc_core::sc_module_name& name)
: component(name)
, m_mutex("target_mutex")
, in("in")
, endian("endian", host_endian())
, read_latency("read_latency", 0u)
, write_latency("write_latency", 0u) {
    in.register_b_transport(this, &register_target::b_transport);
    in.register_transport_dbg(this, &register_target::transport_dbg);
    in.register_get_direct_mem_ptr(this, &register_target::get_direct_mem_ptr);
}

register_target::context& register_target::current() { return m_contexts[sc_core::sc_get_current_process_handle().get_process_object()]; }

unsigned int register_target::dispatch(tlm::tlm_generic_payload& tx, bool debug) {
    auto info = tx_get_sbi(tx);
    info.is_debug |= debug;
    auto& context = current();
    const auto* previous = context.info;
    context.info = &info;
    try {
        unsigned int bytes = 0;
        if(tx.get_streaming_width() && tx.get_streaming_width() != tx.get_data_length())
            tx.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        else if(tx.get_byte_enable_ptr() || tx.get_byte_enable_length())
            tx.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
        else {
            if(!debug)
                context.delay += clock_cycles(tx.is_read() ? read_latency.get_value() : write_latency.get_value());
            const bool swap = endian.get_value() != host_endian();
            tx.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
            for(auto as : {PCIE_AS_DEFAULT, PCIE_AS_GLOBAL}) {
                auto it = m_registers.find(as);
                if(it != m_registers.end())
                    bytes += it->second.receive(tx, info.is_debug, swap, context.delay, {});
                if(tx.get_response_status() != tlm::TLM_INCOMPLETE_RESPONSE)
                    break;
            }
            if(tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
                tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }
        context.info = previous;
        return bytes;
    } catch(...) {
        context.info = previous;
        throw;
    }
}

void register_target::b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) {
    m_mutex.lock();
    try {
        wait_clock_reset();
        auto& local = current().delay;
        local = delay;
        dispatch(tx, false);
        if(local >= tlm::tlm_global_quantum::instance().get()) {
            wait(local);
            local = sc_core::SC_ZERO_TIME;
        }
        delay = local;
    } catch(...) {
        m_mutex.unlock();
        throw;
    }
    m_mutex.unlock();
}

unsigned int register_target::transport_dbg(tlm::tlm_generic_payload& tx) {
    const auto before = sc_core::sc_time_stamp();
    const auto bytes = dispatch(tx, true);
    SCC_PCIE_ERROR_ON(sc_core::sc_time_stamp() != before, "time advance during debug call");
    return bytes;
}

bool register_target::get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) { return m_dmi.lookup(tx, dmi); }

void register_target::reset() {
    for(auto& [_, regs] : m_registers)
        regs.reset();
    in->invalidate_direct_mem_ptr(0, U64_MAX);
}

void register_target::map_dmi(unsigned char* ptr, std::uint64_t start, std::uint64_t end, ::pci::pci_access access) {
    tlm::tlm_dmi dmi;
    dmi.set_dmi_ptr(ptr);
    dmi.set_start_address(start);
    dmi.set_end_address(end);
    dmi_set_access(dmi, access);
    dmi.set_read_latency(clock_cycles(read_latency));
    dmi.set_write_latency(clock_cycles(write_latency));
    m_dmi.insert(dmi);
}

void register_target::unmap_dmi(std::uint64_t start, std::uint64_t end) {
    if(m_dmi.invalidate(start, end))
        in->invalidate_direct_mem_ptr(start, end);
}

void register_target::remap_dmi(const sc_core::sc_time& read, const sc_core::sc_time& write) {
    for(auto dmi : m_dmi.get_entries()) {
        if(dmi.get_read_latency() == read && dmi.get_write_latency() == write)
            continue;
        in->invalidate_direct_mem_ptr(dmi.get_start_address(), dmi.get_end_address());
        dmi.set_read_latency(read);
        dmi.set_write_latency(write);
        m_dmi.insert(dmi);
    }
}

void register_target::handle_clock_update(const sc_core::sc_time&, const sc_core::sc_time&) {
    remap_dmi(clock_cycles(read_latency), clock_cycles(write_latency));
}

} // namespace pcie_test_support
