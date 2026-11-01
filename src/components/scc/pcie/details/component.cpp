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

#include "scc/pcie/details/component.h"
#include <scc/report.h>

namespace scc::pcie::details {

const std::thread::id component::m_kernel_thread = std::this_thread::get_id();

sc_core::sc_process_b* component::current_process() {
    return std::this_thread::get_id() == m_kernel_thread ? sc_core::sc_get_current_process_b() : nullptr;
}

bool component::is_thread(sc_core::sc_process_b* proc) const {
    if(std::this_thread::get_id() != m_kernel_thread)
        return false;
    if(!proc)
        proc = current_process();
    return proc && proc->proc_kind() == sc_core::SC_THREAD_PROC_;
}

void component::set_current_transaction(tlm::tlm_generic_payload& tx, const tlm_sbi& sbi, unsigned int as, sc_core::sc_process_b* proc) {
    auto& current = lookup_process_data(proc);
    current.tx = &tx;
    current.sbi = &sbi;
    current.as = as;
}

void component::clear_current_transaction(sc_core::sc_process_b* proc) {
    auto& current = lookup_process_data(proc);
    current.tx = nullptr;
    current.sbi = nullptr;
    current.as = PCIE_AS_DEFAULT;
}

sc_core::sc_time& component::local_time(sc_core::sc_process_b* proc) {
    sc_core::sc_time& local = lookup_process_data(proc).time;

    if(proc)
        update_local_time(local, proc);

    return local;
}

sc_core::sc_time component::local_time_stamp(sc_core::sc_process_b* proc) { return sc_core::sc_time_stamp() + local_time(proc); }

bool component::needs_sync(sc_core::sc_process_b* proc) {
    if(!is_thread(proc))
        return false;

    sc_core::sc_time quantum = tlm::tlm_global_quantum::instance().get();
    return local_time(proc) >= quantum;
}

void component::sync(sc_core::sc_process_b* proc) {
    if(proc == nullptr || proc->proc_kind() != sc_core::SC_THREAD_PROC_)
        SCC_PCIE_ERROR("attempt to sync outside of SC_THREAD process");

    sc_core::sc_time& offset = local_time(proc);
    sc_core::wait(offset);
    offset = sc_core::SC_ZERO_TIME;
}

void component::invalidate_dmi(std::uint64_t start, std::uint64_t end) {
    // to be overloaded
}

void component::update_local_time(sc_core::sc_time& local_time, sc_core::sc_process_b* proc) {
    // to be overloaded
}

void component::do_reset() {
    invalidate_target_dmi(0, U64_MAX);

    reset();
}

component::component(const sc_core::sc_module_name& nm, bool dmi, unsigned int bus)
: sc_core::sc_module(nm)
, m_registers()
, m_clkrst_ev("clkrst_ev")
, allow_dmi("allow_dmi", dmi)
, endian("endian", host_endian())
, read_latency("read_latency", 0u)
, write_latency("write_latency", 0u)
, clk("clk")
, rst("rst") {
    SC_METHOD(clock_changed);
    sensitive << clk;

    rst.register_nb_transport([this](::tlm::scc::tlm_signal_gp<bool>& tx, ::tlm::tlm_phase&, sc_core::sc_time&) {
        if(m_reset_active != tx.get_value()) {
            m_reset_active = tx.get_value();
            if(m_reset_active)
                do_reset();
            m_clkrst_ev.notify(sc_core::SC_ZERO_TIME);
        }
        return ::tlm::TLM_COMPLETED;
    });
}

component::~component() {
    for(auto [_, regs] : m_registers)
        delete regs;
}

void component::reset() {
    for(auto [_, regs] : m_registers)
        regs->reset();
}

void component::wait_clock_reset() {
    if(!is_thread())
        return;

    while(clk.read() == sc_core::SC_ZERO_TIME || m_reset_active)
        wait(m_clkrst_ev);
}

void component::wait_clock_cycle() {
    wait_clock_reset();
    wait(clock_cycle());
}

void component::wait_clock_cycles(std::uint64_t num) {
    for(std::uint64_t i = 0; i < num; i++)
        wait_clock_cycle();
}

void component::handle_clock_update(const sc_core::sc_time& oldclk, const sc_core::sc_time& newclk) {
    const auto frequency = [](const sc_core::sc_time& period) -> std::uint64_t {
        return period == sc_core::SC_ZERO_TIME ? 0 : static_cast<std::uint64_t>(1.0 / period.to_seconds() + 0.5);
    };
    handle_clock_update(frequency(oldclk), frequency(newclk));
}

void component::clock_changed() {
    const sc_core::sc_time newclk = clk.read();
    if(newclk == m_clock_period)
        return;

    const sc_core::sc_time oldclk = m_clock_period;
    m_clock_period = newclk;
    SCCDEBUG(name()) << "changed clock period from " << oldclk << " to " << newclk;
    handle_clock_update(oldclk, newclk);
    m_clkrst_ev.notify(sc_core::SC_ZERO_TIME);
}

reg_bank& component::lookup_address_space(unsigned int as) {
    auto it = m_registers.find(as);
    if(it != m_registers.end())
        return *it->second;

    auto guard = get_hierarchy_scope(this);
    reg_bank* bank = new reg_bank(fmt::sprintf("as%d", (int)as).c_str());
    m_registers[as] = bank;
    return *bank;
}

reg_bank* component::find_address_space(unsigned int as) const {
    auto it = m_registers.find(as);
    return it != m_registers.end() ? it->second : nullptr;
}

unsigned int component::forward_to_regs(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as) {
    unsigned int bytes = 0;

    auto it = m_registers.find(as);
    if(it != m_registers.end())
        bytes += it->second->receive(tx, info);

    // if no register took the access, try again in the global address space
    if(as != PCIE_AS_GLOBAL && tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
        bytes += forward_to_regs(tx, info, PCIE_AS_GLOBAL);

    return bytes;
}

void component::add_register(reg_base* reg, std::uint64_t offset, unsigned int as) { lookup_address_space(as).insert(reg, offset); }

void component::remove_register(reg_base* reg) {
    for(auto [as, regs] : m_registers)
        regs->remove(reg);
}

std::vector<reg_base*> component::get_registers(unsigned int as) const {
    std::vector<reg_base*> result;
    if(auto* regs = find_address_space(as))
        regs->collect(result);
    return result;
}

unsigned int component::address_space_of(const reg_base& reg) const {
    for(auto [as, regs] : m_registers) {
        if(regs->contains(reg))
            return as;
    }

    SCC_PCIE_ERROR("register %s is not part of %s", reg.name(), name());
}

unsigned int component::address_space_of(const std::string& reg_name) const {
    for(auto [as, regs] : m_registers) {
        if(regs->contains(reg_name))
            return as;
    }

    SCC_PCIE_ERROR("register %s is not part of %s", reg_name.c_str(), name());
}

std::uint64_t component::offset_of(const reg_base& reg, unsigned int as) const {
    auto* regs = find_address_space(as);
    SCC_PCIE_ERROR_ON(!regs, "address space %d of %s has no registers", as, name());

    auto offset = regs->offset_of(reg);
    SCC_PCIE_ERROR_ON(!offset, "register %s is not within address space %d of %s", reg.name(), as, name());

    return offset.value();
}

std::uint64_t component::offset_of(const reg_base& reg) const {
    for(auto [_, regs] : m_registers) {
        if(auto offset = regs->offset_of(reg))
            return offset.value();
    }

    SCC_PCIE_ERROR("register %s is not part of %s", reg.name(), name());
}

std::uint64_t component::offset_of(const std::string& reg_name, unsigned int as) const {
    auto* regs = find_address_space(as);
    SCC_PCIE_ERROR_ON(!regs, "address space %d of %s has no registers", as, name());

    for(auto [offset, reg] : *regs) {
        if(reg_name == reg->basename())
            return offset;
    }

    SCC_PCIE_ERROR("register %s is not within address space %d of %s", reg_name.c_str(), as, name());
}

std::uint64_t component::offset_of(const std::string& reg_name) const {
    for(auto [_, regs] : m_registers) {
        for(auto [offset, reg] : *regs) {
            if(reg_name == reg->basename())
                return offset;
        }
    }

    SCC_PCIE_ERROR("register %s is not part of %s", reg_name.c_str(), name());
}

void component::map_dmi(const tlm::tlm_dmi& dmi, unsigned int as) {
    tlm::tlm_dmi copy(dmi);
    copy.set_read_latency(read_cycles());
    copy.set_write_latency(write_cycles());
    target_for(as).dmi.insert(copy);
}

void component::map_dmi(unsigned char* ptr, std::uint64_t start, std::uint64_t end, ::pci::pci_access acs, unsigned int as) {
    tlm::tlm_dmi dmi;
    dmi.set_dmi_ptr(ptr);
    dmi.set_start_address(start);
    dmi.set_end_address(end);
    dmi_set_access(dmi, acs);
    map_dmi(dmi, as);
}

unsigned int component::transport(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as) {
    sc_dt::uint64 addr = tx.get_address();
    unsigned char* ptr = tx.get_data_ptr();
    unsigned int length = tx.get_data_length();
    unsigned int swidth = tx.get_streaming_width();
    unsigned char* be_ptr = tx.get_byte_enable_ptr();
    unsigned int be_length = tx.get_byte_enable_length();
    unsigned int be_index = 0;
    unsigned int nbytes = 0;
    bool clear_tx = false;

    if(!in_transaction()) {
        set_current_transaction(tx, info, as);
        clear_tx = true;
    }

    SCC_PCIE_ERROR_ON(ptr == nullptr, "transaction data pointer cannot be null");
    SCC_PCIE_ERROR_ON(length == 0, "transaction data length cannot be zero");

    if(tx.get_response_status() != tlm::TLM_INCOMPLETE_RESPONSE)
        SCC_PCIE_ERROR("invalid in-bound transaction response status");

    if(swidth == 0)
        swidth = length;

    unsigned int npulses = length / swidth;
    for(unsigned int pulse = 0; pulse < npulses && tx.get_response_status() >= tlm::TLM_INCOMPLETE_RESPONSE; pulse++) {
        if(!info.is_debug) {
            local_time() += tx.is_read() ? clock_cycles(read_latency) : clock_cycles(write_latency);
        }

        if(be_ptr == nullptr) {
            tx.set_data_ptr(ptr + pulse * swidth);
            tx.set_data_length(swidth);
            tx.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
            nbytes += receive(tx, info, as);
        } else {
            for(unsigned int byte = 0; byte < swidth && tx.get_response_status() >= tlm::TLM_INCOMPLETE_RESPONSE; byte++) {
                if(be_ptr[be_index++ % be_length]) {
                    tx.set_address(addr + byte);
                    tx.set_data_ptr(ptr + pulse * swidth + byte);
                    tx.set_data_length(1);
                    tx.set_streaming_width(1);
                    tx.set_byte_enable_ptr(nullptr);
                    tx.set_byte_enable_length(0);
                    tx.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
                    nbytes += receive(tx, info, as);
                }
            }
        }
    }

    if(tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
        SCC_PCIE_ERROR("invalid out-bound transaction response status");

    tx.set_address(addr);
    tx.set_data_ptr(ptr);
    tx.set_data_length(length);
    tx.set_streaming_width(swidth);
    tx.set_byte_enable_ptr(be_ptr);
    tx.set_byte_enable_length(be_length);

    if(clear_tx)
        clear_current_transaction();

    // check for quantum overshoot
    if(!info.is_debug && needs_sync())
        sync();

    return nbytes;
}

unsigned int component::receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as) {
    unsigned int bytes = 0;
    unsigned int width = tx.get_streaming_width();

    // no streaming support
    if(width && width != tx.get_data_length()) {
        tx.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return 0;
    }

    // no byte-enable support
    if(tx.get_byte_enable_ptr() || tx.get_byte_enable_length()) {
        tx.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
        return 0;
    }

    bytes = forward_to_regs(tx, info, as);
    if(tx.get_response_status() != tlm::TLM_INCOMPLETE_RESPONSE) // stop if at least one reg took the access
        return bytes;

    tlm::tlm_response_status rs = tlm::TLM_OK_RESPONSE;
    const range addr(tx);
    if(tx.is_read())
        rs = read(addr, tx.get_data_ptr(), info, as);
    if(tx.is_write())
        rs = write(addr, tx.get_data_ptr(), info, as);

    if(rs == tlm::TLM_INCOMPLETE_RESPONSE)
        rs = tlm::TLM_ADDRESS_ERROR_RESPONSE;
    tx.set_response_status(rs);
    return tx.is_response_ok() ? addr.length() : 0;
}

tlm::tlm_response_status component::read(const range& addr, void* data, const tlm_sbi& info, unsigned int as) {
    return read(addr, data, info); // to be overloaded
}

tlm::tlm_response_status component::read(const range& addr, void* data, const tlm_sbi& info) {
    return tlm::TLM_INCOMPLETE_RESPONSE; // to be overloaded
}

tlm::tlm_response_status component::write(const range& addr, const void* data, const tlm_sbi& info, unsigned int as) {
    return write(addr, data, info); // to be overloaded
}

tlm::tlm_response_status component::write(const range& addr, const void* data, const tlm_sbi& info) {
    return tlm::TLM_INCOMPLETE_RESPONSE; // to be overloaded
}

void component::handle_clock_update(std::uint64_t oldclk, std::uint64_t newclk) {
    const sc_core::sc_time rlat = clock_cycles(read_latency);
    const sc_core::sc_time wlat = clock_cycles(write_latency);
    remap_dmi(rlat, wlat);
}

component::target_state& component::target_for(unsigned int as) {
    auto& state = m_targets[as];
    if(!state) {
        auto guard = get_hierarchy_scope(this);
        state = std::make_unique<target_state>();
    }
    return *state;
}

unsigned int component::dispatch_target(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as) {
    const bool nested = in_transaction();
    auto* previous = nested ? const_cast<tlm::tlm_generic_payload*>(&current_transaction()) : nullptr;
    const auto* previous_info = nested ? &current_sideband() : nullptr;
    const auto previous_space = current_transaction_address_space();
    auto restore = [&] {
        if(previous)
            set_current_transaction(*previous, *previous_info, previous_space);
        else
            clear_current_transaction();
    };
    set_current_transaction(tx, info, as);
    try {
        SCC_PCIE_ERROR_ON(tx.get_response_status() != tlm::TLM_INCOMPLETE_RESPONSE, "invalid in-bound transaction response status");
        auto bytes = transport(tx, info, as);
        SCC_PCIE_ERROR_ON(tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE, "invalid out-bound transaction response status");
        restore();
        return bytes;
    } catch(...) {
        restore();
        throw;
    }
}

void component::b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay, unsigned int as) {
    SCC_PCIE_ERROR_ON(!is_thread(), "b_transport outside SC_THREAD");
    auto& state = target_for(as);
    state.mutex.lock();
    try {
        wait_clock_reset();
        const auto info = tx_get_sbi(tx);
        local_time() = delay;
        tx.set_dmi_allowed(false);
        tlm::tlm_dmi dmi;
        if(allow_dmi && state.dmi.lookup(tx, dmi)) {
            if(info.is_excl && tx.is_read()) {
                for(auto& invalidate : state.invalidators)
                    invalidate(tx.get_address(), tx.get_address() + tx.get_data_length() - 1);
            } else
                tx.set_dmi_allowed(true);
        }
        if(state.exmon.update(tx))
            dispatch_target(tx, info, as);
        else
            tx.set_response_status(tlm::TLM_OK_RESPONSE);
        delay = local_time();
    } catch(...) {
        state.mutex.unlock();
        throw;
    }
    state.mutex.unlock();
}

unsigned int component::transport_dbg(tlm::tlm_generic_payload& tx, unsigned int as) {
    const auto before = sc_core::sc_time_stamp();
    auto bytes = dispatch_target(tx, tx_get_sbi(tx) | SBI_DEBUG, as);
    SCC_PCIE_ERROR_ON(std::this_thread::get_id() == m_kernel_thread && sc_core::sc_time_stamp() != before,
                      "time advance during debug call");
    return bytes;
}

bool component::target_get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as) {
    if(!allow_dmi)
        return false;
    auto& state = target_for(as);
    dmi.allow_read_write();
    dmi.set_start_address(0);
    dmi.set_end_address(U64_MAX);
    if(!state.dmi.lookup(tx, dmi) && !get_direct_mem_ptr(tx, dmi, as))
        return false;
    return state.exmon.override_dmi(tx, dmi);
}

bool component::get_direct_mem_ptr(tlm::tlm_generic_payload&, tlm::tlm_dmi&, unsigned int) { return false; }

void component::invalidate_target_dmi(std::uint64_t start, std::uint64_t end) {
    for(auto& [_, state] : m_targets)
        for(auto& invalidate : state->invalidators)
            invalidate(start, end);
}

void component::unmap_dmi(std::uint64_t start, std::uint64_t end) {
    for(auto& [_, state] : m_targets)
        if(state->dmi.invalidate(start, end))
            for(auto& invalidate : state->invalidators)
                invalidate(start, end);
}

void component::remap_dmi(const sc_core::sc_time& rdlat, const sc_core::sc_time& wrlat) {
    for(auto& [_, state] : m_targets) {
        auto entries = state->dmi.get_entries();
        for(auto entry : entries) {
            if(entry.get_read_latency() == rdlat && entry.get_write_latency() == wrlat)
                continue;
            for(auto& invalidate : state->invalidators)
                invalidate(entry.get_start_address(), entry.get_end_address());
            entry.set_read_latency(rdlat);
            entry.set_write_latency(wrlat);
            state->dmi.insert(entry);
        }
    }
}

} // namespace scc::pcie::details
