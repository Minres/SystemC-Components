// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#include "host.h"
#include <scc/report.h>
#include <scc/utilities.h>

namespace scc {
namespace pci {

static void cam_decode_cfg(std::uint64_t addr, std::uint32_t& bus, std::uint32_t& devfn, std::uint32_t& offset) {
    offset = addr & 0xff;
    devfn = (addr >> 8) & 0xff;
    bus = (addr >> 16) & 0xff;
}

static void ecam_decode_cfg(std::uint64_t addr, std::uint32_t& bus, std::uint32_t& devfn, std::uint32_t& offset) {
    offset = addr & 0xfff;
    devfn = (addr >> 12) & 0xff;
    bus = (addr >> 20) & 0x1ff;
}

static ::pci::pci_address_space pci_target_space(int bar) {
    SCC_PCIE_ERROR_ON(bar < 0 || bar > 5, "invalid bar %d", bar);
    return (::pci::pci_address_space)(::pci::PCI_AS_BAR0 + bar);
}

static ::pci::pci_irq pci_irq_swizzle(::pci::pci_irq irq, std::uint32_t devno) {
    SCC_PCIE_ERROR_ON(irq < ::pci::PCI_IRQ_A || irq > ::pci::PCI_IRQ_D, "irq invalid");
    return (::pci::pci_irq)((irq - 1) % 4 + 1);
}

const host::pci_mapping host::MAP_NONE = {
    /* devno = */ ~0u,
    /* limit = */ 0u,
    /* barno = */ -1,
    /* space = */ ::pci::PCI_AS_CFG,
    /* addr  = */ {0, ~0ull},
    /* dmi   = */ false,
};

const host::pci_mapping& host::lookup(const pcie::details::range& addr, bool io) const {
    const std::vector<pci_mapping>& map = io ? m_map_io : m_map_mmio;
    for(auto& entry : map) {
        if(entry.addr.includes(addr))
            return entry;
    }

    return MAP_NONE;
}

const host::pci_mapping& host::rev_lookup(std::uint32_t devno, int barno) const {
    for(auto& entry : m_map_mmio) {
        if(entry.devno == devno && entry.barno == barno)
            return entry;
    }

    return MAP_NONE;
}

host::host(const sc_core::sc_module_name& nm, bool express, std::size_t mmio_ports, std::size_t io_ports)
: pcie::details::component(nm)
, ::pci::pci_initiator()
, pcie("pcie", express)
, allow_dmi("allow_dmi", true)
, dma_out("dma_out")
, cfg_in("cfg_in")
, mmio_in("mmio_in", mmio_ports)
, io_in("io_in", io_ports)
, pci_out("pci_out", 256u)
, irq_a("irq_a")
, irq_b("irq_b")
, irq_c("irq_c")
, irq_d("irq_d") {

    message_in.register_b_transport(this, &host::message_b_transport);
    message_in.register_nb_transport_fw(this, &host::message_nb_transport);
    message_in.register_transport_dbg(this, &host::message_debug);
    message_in.register_get_direct_mem_ptr(this, &host::message_dmi);
    for(auto& target : m_targets)
        target = std::make_unique<target_state>();
    dma_out.register_invalidate_direct_mem_ptr(this, &host::invalidate_dma_dmi);
    cfg_in.register_b_transport(this, &host::cfg_b_transport);
    cfg_in.register_transport_dbg(this, &host::cfg_transport_dbg);
    cfg_in.register_get_direct_mem_ptr(this, &host::cfg_get_dmi);
    for(auto& socket : mmio_in) {
        socket.register_b_transport(this, &host::mmio_b_transport);
        socket.register_transport_dbg(this, &host::mmio_transport_dbg);
        socket.register_get_direct_mem_ptr(this, &host::mmio_get_dmi);
    }
    for(auto& socket : io_in) {
        socket.register_b_transport(this, &host::io_b_transport);
        socket.register_transport_dbg(this, &host::io_transport_dbg);
        socket.register_get_direct_mem_ptr(this, &host::io_get_dmi);
    }
}

sc_core::sc_time& host::local_time() { return m_local_times[sc_core::sc_get_current_process_handle().get_process_object()]; }

bool host::needs_sync() { return is_thread() && local_time() >= tlm::tlm_global_quantum::instance().get(); }

void host::sync() {
    SCC_PCIE_ERROR_ON(!is_thread(), "attempt to sync outside SC_THREAD");
    auto& delay = local_time();
    wait(delay);
    delay = sc_core::SC_ZERO_TIME;
}

void host::b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay, unsigned int as) {
    SCC_PCIE_ERROR_ON(!is_thread(), "b_transport outside SC_THREAD");
    auto& target = *m_targets.at(as);
    target.mutex.lock();
    try {
        wait_clock_reset();
        local_time() = delay;
        tx.set_dmi_allowed(false);
        if(!tx.get_data_ptr() || !tx.get_data_length())
            tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        else if(target.exclusive.update(tx))
            transport(tx, pcie::details::tx_get_sbi(tx), as);
        else
            tx.set_response_status(tlm::TLM_OK_RESPONSE);
        delay = local_time();
    } catch(...) {
        target.mutex.unlock();
        throw;
    }
    target.mutex.unlock();
}

unsigned int host::transport_dbg(tlm::tlm_generic_payload& tx, unsigned int as) {
    const auto before = sc_core::sc_time_stamp();
    const auto bytes = transport(tx, pcie::details::tx_get_sbi(tx) | pcie::details::SBI_DEBUG, as);
    SCC_PCIE_ERROR_ON(sc_core::sc_time_stamp() != before, "time advance during debug call");
    return bytes;
}

bool host::target_get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as) {
    return allow_dmi && get_direct_mem_ptr(tx, dmi, as) && m_targets.at(as)->exclusive.override_dmi(tx, dmi);
}

void host::reset() {
    cfg_in->invalidate_direct_mem_ptr(0, pcie::details::U64_MAX);
    for(auto& socket : mmio_in)
        socket->invalidate_direct_mem_ptr(0, pcie::details::U64_MAX);
    for(auto& socket : io_in)
        socket->invalidate_direct_mem_ptr(0, pcie::details::U64_MAX);
}

void host::cfg_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) { b_transport(tx, delay, ::pci::PCI_AS_CFG); }
unsigned int host::cfg_transport_dbg(tlm::tlm_generic_payload& tx) { return transport_dbg(tx, ::pci::PCI_AS_CFG); }
bool host::cfg_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) { return target_get_direct_mem_ptr(tx, dmi, ::pci::PCI_AS_CFG); }

void host::mmio_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) { b_transport(tx, delay, ::pci::PCI_AS_MMIO); }
unsigned int host::mmio_transport_dbg(tlm::tlm_generic_payload& tx) { return transport_dbg(tx, ::pci::PCI_AS_MMIO); }
bool host::mmio_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) { return target_get_direct_mem_ptr(tx, dmi, ::pci::PCI_AS_MMIO); }

void host::io_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) { b_transport(tx, delay, ::pci::PCI_AS_IO); }
unsigned int host::io_transport_dbg(tlm::tlm_generic_payload& tx) { return transport_dbg(tx, ::pci::PCI_AS_IO); }
bool host::io_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) { return target_get_direct_mem_ptr(tx, dmi, ::pci::PCI_AS_IO); }

host::~host() {
    // nothing to do
}

const char* host::kind() const {
    if(pcie)
        return "scc::pcie::host";
    else
        return "scc::pci::host";
}

unsigned int host::transport(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& sideband, unsigned int space) {
    if((!tx.is_read() && !tx.is_write()) || !tx.get_data_ptr() || !tx.get_data_length()) {
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        return 0;
    }

    std::uint64_t size = tx.get_data_length();

    // max 64bit, only naturally aligned accesses
    if(size > 8 || tx.get_address() % std::min<std::uint64_t>(size, 4)) {
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        return 0;
    }

    // no streaming
    if(tx.get_streaming_width() != size) {
        tx.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return 0;
    }

    // no byte-enable support
    if(tx.get_byte_enable_ptr() || tx.get_byte_enable_length()) {
        tx.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
        return 0;
    }

    ::pci::pci_payload pci{};
    pci.command = ::pci::pci_translate_command(tx.get_command());
    pci.response = ::pci::PCI_RESP_INCOMPLETE;
    pci.space = (::pci::pci_address_space)space;
    pci.debug = sideband.is_debug;
    pci.addr = tx.get_address();
    pci.size = size;
    pci.data = 0;
    pci.dmihint = false;

    if(tx.is_write())
        memcpy(&pci.data, tx.get_data_ptr(), pci.size);

    switch(space) {
    case ::pci::PCI_AS_MMIO:
        pci_transport(pci, false);
        break;

    case ::pci::PCI_AS_IO:
        pci_transport(pci, true);
        break;

    case ::pci::PCI_AS_CFG:
        pci_transport_cfg(pci);
        break;

    default:
        SCC_PCIE_ERROR("invalid address space %d", (int)space);
    }

    if(tx.is_read())
        memcpy(tx.get_data_ptr(), &pci.data, pci.size);

    tx.set_response_status(::pci::pci_translate_response(pci.response));
    tx.set_dmi_allowed(pci.dmihint);
    return tx.is_response_ok() ? tx.get_data_length() : 0;
}

void host::pci_transport(::pci::pci_payload& tx, bool io) {
    const pcie::details::range addr(tx.addr, tx.addr + tx.size - 1);
    const auto& mapping = lookup(addr, io);
    if(!mapping.is_valid()) {
        tx.response = ::pci::PCI_RESP_ADDRESS_ERROR;
        return;
    }

    if(tx.size > mapping.limit) {
        tx.response = ::pci::PCI_RESP_COMMAND_ERROR;
        return;
    }

    if(!has_device(mapping.devno))
        SCC_PCIE_ERROR("invalid PCI mapping to nonexistent device");

    tx.addr -= mapping.addr.start;
    tx.space = pci_target_space(mapping.barno);
    pci_out[mapping.devno].transport(tx);
}

void host::pci_transport_cfg(::pci::pci_payload& tx) {
    std::uint32_t bus, devno, offset;
    std::uint64_t addr = tx.addr;

    if(pcie)
        ecam_decode_cfg(addr, bus, devno, offset);
    else
        cam_decode_cfg(addr, bus, devno, offset);

    // not an error to access nonexistent devices or buses
    if(bus != 0 || !has_device(devno)) {
        tx.response = ::pci::PCI_RESP_SUCCESS;
        tx.data = ~0u;
        return;
    }

    tx.addr = offset;
    pci_out[devno].transport(tx);
    tx.addr = addr;

    // treat nonexistent registers as reserved memory
    if(tx.is_address_error()) {
        tx.response = ::pci::PCI_RESP_SUCCESS;
        tx.data = 0;
    }
}

void host::pci_bar_map(const ::pci::pci_initiator_socket& s, const ::pci::pci_bar& bar) {
    pci_bar_unmap(s, bar.barno);
    ::pci::pci_address_space space = pci_target_space(bar.barno);

    std::uint32_t devno = pci_devno(s);
    std::uint32_t limit = bar.is_64bit ? 8 : 4;
    pcie::details::range addr(bar.addr, bar.addr + bar.size - 1);
    pci_mapping mapping{devno, limit, bar.barno, space, addr};

    if(bar.is_io) {
        m_map_io.push_back(mapping);
        return;
    }

    m_map_mmio.push_back(mapping);
}

void host::pci_bar_unmap(const ::pci::pci_initiator_socket& socket, int barno) {
    std::uint32_t devno = pci_devno(socket);

    for(auto it = m_map_io.begin(); it != m_map_io.end();) {
        if(it->devno == devno && it->barno == barno)
            it = m_map_io.erase(it);
        else
            it++;
    }

    for(auto it = m_map_mmio.begin(); it != m_map_mmio.end();) {
        if(it->devno == devno && it->barno == barno) {
            invalidate_dmi_mapping(*it, 0ull, ~0ull);
            it = m_map_mmio.erase(it);
        } else {
            it++;
        }
    }
}

void host::invalidate_dma_dmi(sc_dt::uint64 start, sc_dt::uint64 end) { m_dma_dmi_cache.invalidate(start, end); }

void* host::pci_dma_ptr(const ::pci::pci_initiator_socket& socket, ::pci::pci_access rw, std::uint64_t addr, std::uint64_t size) {
    if(!allow_dmi || !size || size > UINT_MAX || addr > pcie::details::U64_MAX - (size - 1))
        return nullptr;
    const auto access = rw;
    const pcie::details::range mem(addr, addr + size - 1);
    tlm::tlm_dmi dmi;
    if(!m_dma_dmi_cache.lookup(mem, access, dmi)) {
        tlm::tlm_generic_payload tx;
        pcie::details::tx_setup(tx, pcie::details::tlm_command_from_access(access), addr, nullptr, static_cast<unsigned>(size));
        pcie::details::tx_set_sbi(tx, pcie::details::sbi_cpuid(pci_devno(socket)));
        if(!dma_out->get_direct_mem_ptr(tx, dmi))
            return nullptr;
        m_dma_dmi_cache.insert(dmi);
    }
    return pcie::details::dmi_check_access(dmi, access) && mem.inside(dmi) ? pcie::details::dmi_get_ptr(dmi, addr) : nullptr;
}

bool host::dma_transport(const ::pci::pci_initiator_socket& socket, tlm::tlm_command command, std::uint64_t addr, std::uint64_t size,
                         void* data) {
    if(!data || !size || size > UINT_MAX || addr > pcie::details::U64_MAX - (size - 1))
        return false;
    SCC_PCIE_ERROR_ON(!is_thread(), "non-debug DMA access outside SC_THREAD forbidden");
    if(needs_sync())
        sync();
    tlm::tlm_dmi dmi;
    if(allow_dmi && m_dma_dmi_cache.lookup(addr, size, command, dmi)) {
        if(command == tlm::TLM_READ_COMMAND) {
            memcpy(data, pcie::details::dmi_get_ptr(dmi, addr), size);
            local_time() += dmi.get_read_latency();
        } else {
            memcpy(pcie::details::dmi_get_ptr(dmi, addr), data, size);
            local_time() += dmi.get_write_latency();
        }
        if(needs_sync())
            sync();
        return true;
    }

    tlm::tlm_generic_payload tx;
    pcie::details::tx_setup(tx, command, addr, data, static_cast<unsigned>(size));
    pcie::details::tx_set_sbi(tx, pcie::details::sbi_cpuid(pci_devno(socket)));
    sc_core::sc_time& delay = local_time();
    const sc_core::sc_time before = sc_core::sc_time_stamp() + delay;
    dma_out->b_transport(tx, delay);
    SCC_PCIE_ERROR_ON(sc_core::sc_time_stamp() + delay < before, "DMA b_transport time went backwards");
    if(needs_sync())
        sync();
    if(allow_dmi && tx.is_dmi_allowed()) {
        tx.set_address(addr);
        if(dma_out->get_direct_mem_ptr(tx, dmi))
            m_dma_dmi_cache.insert(dmi);
    }
    return tx.is_response_ok();
}

bool host::pci_dma_read(const ::pci::pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size, void* data) {
    return dma_transport(socket, tlm::TLM_READ_COMMAND, addr, size, data);
}

bool host::pci_dma_write(const ::pci::pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size, const void* data) {
    return dma_transport(socket, tlm::TLM_WRITE_COMMAND, addr, size, const_cast<void*>(data));
}

void host::pci_interrupt(const ::pci::pci_initiator_socket& socket, ::pci::pci_irq irq, bool state) {
    ::pci::pci_irq actual = pci_irq_swizzle(irq, pci_devno(socket));
    switch(actual) {
    case ::pci::PCI_IRQ_A:
        irq_a.write_now(state);
        break;

    case ::pci::PCI_IRQ_B:
        irq_b.write_now(state);
        break;

    case ::pci::PCI_IRQ_C:
        irq_c.write_now(state);
        break;

    case ::pci::PCI_IRQ_D:
        irq_d.write_now(state);
        break;

    default:
        SCC_PCIE_ERROR("invalid PCI_IRQ %d", (int)actual);
    }
}

void host::pci_dmi_invalidate(const ::pci::pci_initiator_socket& socket, int bar, std::uint64_t start, std::uint64_t end) {
    std::uint32_t devno = pci_devno(socket);
    const auto& m = rev_lookup(devno, bar);
    if(!m.is_valid())
        SCC_PCIE_ERROR("invalid DMI invalidation from dev%u bar%u", devno, bar);

    invalidate_dmi_mapping(m, start, end);
}

bool host::get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as) {
    // do not serve DMI for config or IO mappings
    if(as != ::pci::PCI_AS_MMIO)
        return false;

    const auto& m = lookup(tx, false);
    if(!m.is_valid())
        return false;

    if(!has_device(m.devno))
        SCC_PCIE_ERROR("invalid PCI mapping to nonexistent device");

    ::pci::pci_payload pci{};
    pci.command = ::pci::pci_translate_command(tx.get_command());
    pci.response = ::pci::PCI_RESP_INCOMPLETE;
    pci.space = (::pci::pci_address_space)m.space;
    pci.debug = false;
    pci.addr = tx.get_address() - m.addr.start;
    pci.size = tx.get_data_length();
    pci.data = 0;
    pci.dmihint = false;

    if(!pci_out[m.devno]->pci_get_dmi_ptr(pci, dmi))
        return false;

    std::uint64_t s = dmi.get_start_address() + m.addr.start;
    std::uint64_t e = dmi.get_end_address() + m.addr.start;

    if(s < m.addr.start) {
        SCCWARN(name()) << fmt::sprintf("truncating DMI start from 0x%016llx to 0x%016llx", s, m.addr.start);
        s = m.addr.start;
    }

    if(e > m.addr.end) {
        SCCWARN(name()) << fmt::sprintf("truncating DMI end from 0x%016llx to 0x%016llx", e, m.addr.end);
        e = m.addr.end;
    }

    dmi.set_start_address(s);
    dmi.set_end_address(e);

    m.dmi = true;

    return true;
}

void host::invalidate_dmi_mapping(const pci_mapping& m, std::uint64_t start, std::uint64_t end) {
    if(!m.dmi) // have we ever given out DMI for this mapping?
        return;

    if(start >= m.addr.length())
        return;

    if(end >= m.addr.length())
        end = m.addr.length() - 1;

    start += m.addr.start;
    end += m.addr.start;

    if(start <= m.addr.start && end >= m.addr.end)
        m.dmi = false;

    for(auto& socket : mmio_in)
        socket->invalidate_direct_mem_ptr(start, end);
}

} // namespace pci
} // namespace scc
