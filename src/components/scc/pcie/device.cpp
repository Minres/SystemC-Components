// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#include "device.h"
#include "scc/resetable.h"
#include <scc/report.h>

namespace scc {
namespace pci {

configuration_registers::configuration_registers(const ::pci::pci_config& cfg, bool pcie, std::function<bool()> big_endian)
: scc::tlm_target<scc::LT>(m_clock, "cfg_socket")
, m_big_endian(std::move(big_endian))
, pci_vendor_id("pci_vendor_id", cfg.vendor_id, *this)
, pci_device_id("pci_device_id", cfg.device_id, *this)
, pci_command("pci_command", 0, *this)
, pci_status("pci_status",
             pcie ? device::PCI_STATUS_CAPABILITY_LIST
                  : device::PCI_STATUS_CAPABILITY_LIST | device::PCI_STATUS_66MHZ_CAPABLE | device::PCI_STATUS_FAST_B2B,
             *this)
, pci_class("pci_class", cfg.class_code, *this)
, pci_cache_line("pci_cache_line", 0, *this)
, pci_latency_timer("pci_latency_timer", 0, *this)
, pci_header_type("pci_header_type", 0, *this)
, pci_bist("pci_bist", 0, *this)
, pci_bars{{scc::sc_register_w_storage<std::uint32_t>("pci_bars_0", 0, *this),
            scc::sc_register_w_storage<std::uint32_t>("pci_bars_1", 0, *this),
            scc::sc_register_w_storage<std::uint32_t>("pci_bars_2", 0, *this),
            scc::sc_register_w_storage<std::uint32_t>("pci_bars_3", 0, *this),
            scc::sc_register_w_storage<std::uint32_t>("pci_bars_4", 0, *this),
            scc::sc_register_w_storage<std::uint32_t>("pci_bars_5", 0, *this)}}
, pci_subvendor_id("pci_subvendor_id", cfg.subvendor_id, *this)
, pci_subdevice_id("pci_subdevice_id", cfg.subsystem_id, *this)
, pci_cap_ptr("pci_cap_ptr", 0, *this)
, pci_int_line("pci_int_line", 0, *this)
, pci_int_pin("pci_int_pin", cfg.int_pin, *this)
, pci_min_grant("pci_min_grant", ::pci::pci_get_min_grant(cfg), *this)
, pci_max_latency("pci_max_latency", ::pci::pci_get_max_lat(cfg), *this)
, pcie_xcap("pcie_xcap", 0, *this) {
    map(pci_vendor_id, 0x0, ::pci::PCI_ACCESS_READ, false);
    map(pci_device_id, 0x2, ::pci::PCI_ACCESS_READ, false);
    map(pci_command, 0x4, ::pci::PCI_ACCESS_READ_WRITE, true);
    map(pci_status, 0x6, ::pci::PCI_ACCESS_READ_WRITE, true);
    map(pci_class, 0x8, ::pci::PCI_ACCESS_READ, false);
    map(pci_cache_line, 0xc, ::pci::PCI_ACCESS_READ_WRITE, false);
    map(pci_latency_timer, 0xd, ::pci::PCI_ACCESS_READ_WRITE, false);
    map(pci_header_type, 0xe, ::pci::PCI_ACCESS_READ_WRITE, false);
    map(pci_bist, 0xf, ::pci::PCI_ACCESS_READ_WRITE, true);
    for(std::size_t i = 0; i < pci_bars.size(); ++i)
        map(pci_bars[i], 0x10 + 4 * i, ::pci::PCI_ACCESS_READ_WRITE, true);
    map(pci_subvendor_id, 0x2c, ::pci::PCI_ACCESS_READ, false);
    map(pci_subdevice_id, 0x2e, ::pci::PCI_ACCESS_READ, false);
    map(pci_cap_ptr, 0x34, ::pci::PCI_ACCESS_READ, false);
    map(pci_int_line, 0x3c, ::pci::PCI_ACCESS_READ_WRITE, true);
    map(pci_int_pin, 0x3d, ::pci::PCI_ACCESS_READ, true);
    map(pci_min_grant, 0x3e, ::pci::PCI_ACCESS_READ_WRITE, false);
    map(pci_max_latency, 0x3f, ::pci::PCI_ACCESS_READ_WRITE, false);
    map(pcie_xcap, 0x100, ::pci::PCI_ACCESS_READ, false);
}

unsigned int configuration_registers::access(tlm::tlm_generic_payload& tx, bool debug, sc_core::sc_time& delay) {
    tx.set_dmi_allowed(false);
    if(tx.get_data_length() > 8 || (tx.get_streaming_width() && tx.get_streaming_width() != tx.get_data_length())) {
        tx.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return 0;
    }
    if(tx.get_byte_enable_ptr() || tx.get_byte_enable_length()) {
        tx.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
        return 0;
    }
    tx.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
    const bool swap = m_big_endian() != (pcie::details::host_endian() == pcie::details::ENDIAN_BIG);
    const auto bytes = m_registers.receive(tx, debug, swap, delay, [&delay] {
        sc_core::wait(delay);
        delay = sc_core::SC_ZERO_TIME;
    });
    if(tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
        tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
    return bytes;
}

void configuration_registers::b_tranport_cb(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) { access(tx, false, delay); }

unsigned int configuration_registers::tranport_dbg_cb(tlm::tlm_generic_payload& tx) {
    if(tx.get_command() == tlm::TLM_IGNORE_COMMAND)
        return scc::tlm_target<scc::LT>::tranport_dbg_cb(tx);
    sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
    return access(tx, true, delay);
}

capability::capability(const std::string& nm, ::pci::pci_cap_id id)
: name(nm)
, registers()
, dev(dynamic_cast<device*>(sc_core::sc_get_current_object()))
, cap_id()
, nxt_ptr() {
    SCC_PCIE_ERROR_ON(!dev, "PCI capability declared outside pci device");

    std::uint8_t prev_ptr = dev->curr_cap_ptr;
    dev->curr_cap_ptr = dev->curr_cap_off;

    cap_id = new_cap_reg_ro<std::uint8_t>("cap_id", id);
    nxt_ptr = new_cap_reg_ro<std::uint8_t>("nxt_ptr", prev_ptr);
}

capability::~capability() {
    // Configuration registers are owned by cfg_regs.
}

cap_pm::cap_pm(const std::string& nm, std::uint16_t caps)
: capability(nm, ::pci::PCI_CAPABILITY_PM)
, pm_caps()
, pm_ctrl() {
    pm_caps = new_cap_reg_ro<std::uint16_t>("pm_caps", caps);
    pm_ctrl = new_cap_reg_rw<std::uint32_t>("pm_ctrl", 0);
    pm_ctrl->r.set_write_cb([this](auto&, const auto& value) {
        dev->write_pm_ctrl(value);
        return true;
    });
}

void cap_msi::set_pending(unsigned int vector, bool set) {
    if(!msi_pending)
        return;

    const std::uint32_t mask = 1u << vector;

    if(set)
        msi_pending->v |= mask;
    else
        msi_pending->v &= ~mask;
}

cap_msi::cap_msi(const std::string& nm, std::uint16_t control)
: capability(nm, ::pci::PCI_CAPABILITY_MSI)
, msi_control()
, msi_addr()
, msi_addr_hi()
, msi_data()
, msi_mask()
, msi_pending() {
    msi_control = new_cap_reg_rw<std::uint16_t>("msi_control", control);
    msi_control->r.set_write_cb([this](auto&, const auto& value) {
        dev->write_msi_ctrl(value);
        return true;
    });
    msi_addr = new_cap_reg_rw<std::uint32_t>("msi_addr", 0);
    msi_addr->r.set_write_cb([this](auto&, const auto& value) {
        dev->write_msi_addr(value);
        return true;
    });

    if(control & ::pci::PCI_MSI_64BIT)
        msi_addr_hi = new_cap_reg_rw<std::uint32_t>("msi_addr_hi", 0);

    msi_data = new_cap_reg_rw<std::uint16_t>("msi_data", 0);
    dev->curr_cap_off += 2; // reserved space

    if(control & ::pci::PCI_MSI_VECTOR) {
        msi_mask = new_cap_reg_rw<std::uint32_t>("msi_mask", 0);
        msi_mask->r.set_write_cb([this](auto&, const auto& value) {
            dev->write_msi_mask(value);
            return true;
        });
        msi_pending = new_cap_reg_ro<std::uint32_t>("msi_pending", 0);
    }
}

void cap_msix::set_masked(unsigned int vector, bool set) {
    if(set)
        msix_table[vector].ctrl |= ::pci::PCI_MSIX_MASKED;
    else
        msix_table[vector].ctrl &= ~::pci::PCI_MSIX_MASKED;
}

void cap_msix::set_pending(unsigned int vector, bool set) {
    if(vector >= num_vectors) {
        SCCWARN(dev->name()) << fmt::sprintf("MSI vector out of bounds: %u/%zu", vector, num_vectors);
        return;
    }

    const std::uint32_t mask = 1u << (vector % 32);
    if(set)
        msix_pba[vector / 32] |= mask;
    else
        msix_pba[vector / 32] &= ~mask;
}

cap_msix::cap_msix(const std::string& nm, std::uint32_t bar, std::size_t nvec, std::uint32_t off)
: capability(nm, ::pci::PCI_CAPABILITY_MSIX)
, tbl()
, pba()
, tbl_as(::pci::PCI_AS_BAR0 + bar)
, pba_as(::pci::PCI_AS_BAR0 + bar)
, num_vectors()
, msix_table()
, msix_pba()
, msix_control()
, msix_bir_off() {
    SCC_PCIE_ERROR_ON(bar < 0 || bar >= ::pci::PCI_NUM_BARS, "invalid BAR specified");
    SCC_PCIE_ERROR_ON(off & 7, "offset must be 8 byte aligned");
    SCC_PCIE_ERROR_ON(nvec == 0, "need at least one vector");

    std::size_t tblsz = nvec * sizeof(msix_entry);
    std::size_t pbasz = ((nvec + 31) / 32) * sizeof(std::uint32_t);
    std::size_t total = off + tblsz + pbasz;

    if(dev->m_bars[bar].size < total)
        SCC_PCIE_ERROR("MSIX vector table does not fit into BAR%d", bar);

    std::uint16_t control = (nvec - 1) & ::pci::PCI_MSIX_TABLE_SIZE_MASK;
    std::uint32_t tbl_off = (bar & ::pci::PCI_MSIX_BIR_MASK) | (off & ~::pci::PCI_MSIX_BIR_MASK);
    std::uint32_t pba_off = (bar & ::pci::PCI_MSIX_BIR_MASK) | ((off + tblsz) & ~::pci::PCI_MSIX_BIR_MASK);

    if(control != (nvec - 1))
        SCC_PCIE_ERROR("too many MSIX vectors: %zu", nvec);

    msix_control = new_cap_reg_rw<std::uint16_t>("msix_control", control);
    msix_control->r.set_write_cb([this](auto&, const auto& value) {
        dev->write_msix_ctrl(value);
        return true;
    });
    msix_bir_off = new_cap_reg_ro<std::uint32_t>("msix_bir_off", tbl_off);
    msix_bir_off->r.set_write_cb([this](auto&, const std::uint32_t& val) {
        msix_bir_off->v = val;
        update();
        return true;
    });

    msix_pba_off = new_cap_reg_ro<std::uint32_t>("msix_pba_off", pba_off);
    msix_pba_off->r.set_write_cb([this](auto&, const std::uint32_t& val) {
        msix_pba_off->v = val;
        update();
        return true;
    });

    update();
}

cap_msix::~cap_msix() {
    if(msix_table)
        delete[] msix_table;
    if(msix_pba)
        delete[] msix_pba;
}

void cap_msix::reset() {
    for(std::size_t i = 0; i < num_vectors; i++) {
        msix_table[i].addr = 0;
        msix_table[i].data = 0;
        msix_table[i].ctrl = ::pci::PCI_MSIX_MASKED;
    }

    memset(msix_pba, 0, sizeof(std::uint32_t) * ((num_vectors + 31) / 32));
}

void cap_msix::update() {
    std::uint32_t num_vec = (msix_control->v & ::pci::PCI_MSIX_TABLE_SIZE_MASK) + 1;
    std::uint32_t tbl_bar = msix_bir_off->v & ::pci::PCI_MSIX_BIR_MASK;
    std::uint32_t pba_bar = msix_pba_off->v & ::pci::PCI_MSIX_BIR_MASK;

    tbl_as = ::pci::PCI_AS_BAR0 + tbl_bar;
    pba_as = ::pci::PCI_AS_BAR0 + pba_bar;

    tbl.start = msix_bir_off->v & ~::pci::PCI_MSIX_BIR_MASK;
    pba.start = msix_pba_off->v & ~::pci::PCI_MSIX_BIR_MASK;

    tbl.end = tbl.start + num_vec * sizeof(msix_entry) - 1;
    pba.end = pba.start + ((num_vec + 31) / 32) * sizeof(std::uint32_t) - 1;

    if(tbl.end >= dev->m_bars[tbl_bar].size)
        SCC_PCIE_ERROR("MSIX table does not fit into BAR%u", tbl_bar);
    if(pba.end >= dev->m_bars[pba_bar].size)
        SCC_PCIE_ERROR("MSIX PBA does not fit into BAR%u", pba_bar);

    if(num_vec != num_vectors) {
        delete[] msix_table;
        delete[] msix_pba;
        num_vectors = num_vec;
        msix_table = new msix_entry[num_vec];
        msix_pba = new std::uint32_t[(num_vec + 31) / 32];
    }

    reset();
}

tlm::tlm_response_status cap_msix::read_tbl(const pcie::details::range& addr, void* data) {
    if(addr.length() != 4 || addr.start % 4)
        return tlm::TLM_BURST_ERROR_RESPONSE;

    unsigned int vector = (addr.start - tbl.start) / sizeof(msix_entry);
    unsigned int offset = (addr.start - tbl.start) % sizeof(msix_entry);
    SCC_PCIE_ERROR_ON(vector >= num_vectors, "read out of bounds");

    msix_entry* entry = msix_table + vector;
    memcpy(data, (std::uint8_t*)entry + offset, addr.length());
    return tlm::TLM_OK_RESPONSE;
}

tlm::tlm_response_status cap_msix::write_tbl(const pcie::details::range& addr, const void* data) {
    if(addr.length() != 4 || addr.start % 4)
        return tlm::TLM_BURST_ERROR_RESPONSE;

    unsigned int vector = (addr.start - tbl.start) / sizeof(msix_entry);
    unsigned int offset = (addr.start - tbl.start) % sizeof(msix_entry);
    SCC_PCIE_ERROR_ON(vector >= num_vectors, "read out of bounds");

    msix_entry* entry = msix_table + vector;
    memcpy((std::uint8_t*)entry + offset, data, addr.length());
    entry->addr &= ~3ull;
    entry->ctrl &= ::pci::PCI_MSIX_MASKED;
    dev->m_msix_notify.notify(sc_core::SC_ZERO_TIME);
    return tlm::TLM_OK_RESPONSE;
}

tlm::tlm_response_status cap_msix::read_pba(const pcie::details::range& addr, void* data) {
    if(addr.length() != 4 || addr.start % 4)
        return tlm::TLM_BURST_ERROR_RESPONSE;

    memcpy(data, (std::uint8_t*)msix_pba + (addr.start - pba.start), addr.length());
    return tlm::TLM_OK_RESPONSE;
}

tlm::tlm_response_status cap_msix::write_pba(const pcie::details::range& addr, const void* data) {
    if(addr.length() != 4 || addr.start % 4)
        return tlm::TLM_BURST_ERROR_RESPONSE;

    // ignore writes to pba
    return tlm::TLM_OK_RESPONSE;
}

enum cap_cpie_init_defaults : std::uint32_t {
    PCIE_FLAGS_INIT = ::pci::PCI_EXP_V3 | ::pci::PCI_EXP_TYPE_ENDPOINT,
    PCIE_DEVCAP_INIT = ::pci::PCI_EXP_DEVCAP_MAX_PAYLOAD_512 | ::pci::PCI_EXP_DEVCAP_L0S_128NS | ::pci::PCI_EXP_DEVCAP_L1_UNLIMITED |
                       ::pci::PCI_EXP_DEVCAP_RBE,
    PCIE_DEVCAP2_INIT =
        ::pci::PCI_EXP_DEVCAP2_CTR_B | ::pci::PCI_EXP_DEVCAP2_CTDS | ::pci::PCI_EXP_DEVCAP2_LTR | ::pci::PCI_EXP_DEVCAP2_EXT_FMT,
    PCIE_DEVCTL_INIT = ::pci::PCI_EXP_DEVCTL_RELAX | ::pci::PCI_EXP_DEVCTL_MAX_PAYLOAD_128 | ::pci::PCI_EXP_DEVCTL_NO_SNOOP |
                       ::pci::PCI_EXP_DEVCTL_MAX_READ_512,
    PCIE_LINKCAP_INIT =
        ::pci::PCI_EXP_LINKCAP_MLS_16G | ::pci::PCI_EXP_LINKCAP_MLW_X4 | ::pci::PCI_EXP_LINKCAP_ASPM_L1 | ::pci::PCI_EXP_LINKCAP_ASPM_OC,
    PCIE_LINKCAP2_INIT = ::pci::PCI_EXP_LINKCAP2_SLS_2_5G | ::pci::PCI_EXP_LINKCAP2_SLS_5G | ::pci::PCI_EXP_LINKCAP2_SLS_8G |
                         ::pci::PCI_EXP_LINKCAP2_SLS_16G,
    PCIE_LINKSTS_INIT = ::pci::PCI_EXP_LINKSTS_CLS_16G | ::pci::PCI_EXP_LINKSTS_NLW_X4,
    PCIE_LINKSTS2_INIT =
        ::pci::PCI_EXP_LINKSTS2_EQC | ::pci::PCI_EXP_LINKSTS2_EP1S | ::pci::PCI_EXP_LINKSTS2_EP2S | ::pci::PCI_EXP_LINKSTS2_EP3S,
};

cap_pcie::cap_pcie(const std::string& nm)
: capability(nm, ::pci::PCI_CAPABILITY_PCIE)
, flags(new_cap_reg_ro<std::uint16_t>("flags", PCIE_FLAGS_INIT))
, dev_cap(new_cap_reg_ro<std::uint32_t>("dev_cap", PCIE_DEVCAP_INIT))
, dev_ctl(new_cap_reg_rw<std::uint16_t>("dev_ctl", PCIE_DEVCTL_INIT))
, dev_sts(new_cap_reg_rw<std::uint16_t>("dev_sts", 0))
, link_cap(new_cap_reg_ro<std::uint32_t>("link_cap", PCIE_LINKCAP_INIT))
, link_ctl(new_cap_reg_rw<std::uint16_t>("link_ctl", 0))
, link_sts(new_cap_reg_rw<std::uint16_t>("link_sts", PCIE_LINKSTS_INIT))
, slot_cap(new_cap_reg_ro<std::uint32_t>("slot_cap", 0))
, slot_ctl(new_cap_reg_rw<std::uint16_t>("slot_ctl", 0))
, slot_sts(new_cap_reg_rw<std::uint16_t>("slot_sts", 0))
, root_cap(new_cap_reg_ro<std::uint16_t>("root_cap", 0))
, root_ctl(new_cap_reg_rw<std::uint16_t>("root_ctl", 0))
, root_sts(new_cap_reg_rw<std::uint32_t>("root_sts", 0))
, dev_cap2(new_cap_reg_ro<std::uint32_t>("dev_cap2", PCIE_DEVCAP2_INIT))
, dev_ctl2(new_cap_reg_rw<std::uint16_t>("dev_ctl2", 0))
, dev_sts2(new_cap_reg_rw<std::uint16_t>("dev_sts2", 0))
, link_cap2(new_cap_reg_ro<std::uint32_t>("link_cap2", PCIE_LINKCAP2_INIT))
, link_ctl2(new_cap_reg_rw<std::uint16_t>("link_ctl2", 0))
, link_sts2(new_cap_reg_rw<std::uint16_t>("link_sts2", PCIE_LINKSTS2_INIT))
, slot_cap2(new_cap_reg_ro<std::uint32_t>("slot_cap2", 0))
, slot_ctl2(new_cap_reg_rw<std::uint16_t>("slot_ctl2", 0))
, slot_sts2(new_cap_reg_rw<std::uint16_t>("slot_sts2", 0)) {
    dev_sts->r.set_write_cb([this](auto& reg, const std::uint16_t& val) {
        reg &= ~(val & ::pci::PCI_EXP_DEVSTS_RW1C);
        return true;
    });
}

device::device(const sc_core::sc_module_name& nm, const ::pci::pci_config& cfg)
: pcie::details::component(nm)
, ::pci::pci_target()
, endian("endian", pcie::details::host_endian())
, bar_out("bar_out", ::pci::PCI_NUM_BARS)
, pcie("pcie", cfg.pcie)
, cfg_regs(cfg, pcie, [this] { return is_big_endian(); })
, pci_vendor_id(cfg_regs.pci_vendor_id)
, pci_device_id(cfg_regs.pci_device_id)
, pci_command(cfg_regs.pci_command)
, pci_status(cfg_regs.pci_status)
, pci_class(cfg_regs.pci_class)
, pci_cache_line(cfg_regs.pci_cache_line)
, pci_latency_timer(cfg_regs.pci_latency_timer)
, pci_header_type(cfg_regs.pci_header_type)
, pci_bist(cfg_regs.pci_bist)
, pci_bars(cfg_regs.pci_bars)
, pci_subvendor_id(cfg_regs.pci_subvendor_id)
, pci_subdevice_id(cfg_regs.pci_subdevice_id)
, pci_cap_ptr(cfg_regs.pci_cap_ptr)
, pci_int_line(cfg_regs.pci_int_line)
, pci_int_pin(cfg_regs.pci_int_pin)
, pci_min_grant(cfg_regs.pci_min_grant)
, pci_max_latency(cfg_regs.pci_max_latency)
, pcie_xcap(cfg_regs.pcie_xcap)
, curr_cap_ptr(0)
, curr_cap_off(64)
, m_bars()
, m_irq(::pci::PCI_IRQ_NONE)
, m_pm(nullptr)
, m_msi(nullptr)
, m_msix(nullptr)
, m_pcie(nullptr)
, m_msi_notify("msi_notify")
, m_msix_notify("msix_notify")
, m_cfg_out("cfg_out") {
    message_in.register_b_transport(this, &device::message_b_transport);
    message_in.register_nb_transport_fw(this, &device::message_nb_transport);
    message_in.register_transport_dbg(this, &device::message_debug);
    message_in.register_get_direct_mem_ptr(this, &device::message_dmi);

    m_cfg_out.bind(cfg_regs.socket);
    for(int i = 0; i < ::pci::PCI_NUM_BARS; ++i)
        bar_out[i].register_invalidate_direct_mem_ptr(this, &device::invalidate_bar_dmi, i);

    pci_command.r.set_write_cb([this](auto&, const auto& value) {
        write_command(value);
        return true;
    });
    pci_status.r.set_write_cb([this](auto&, const auto& value) {
        write_status(value);
        return true;
    });
    if(pcie)
        pci_latency_timer.r.set_write_cb([](auto&, const auto&) { return true; });
    pci_header_type.r.set_write_cb([](auto&, const auto&) { return true; });
    pci_cap_ptr.r.set_read_cb([this](const auto&, auto& value) {
        value = static_cast<std::uint8_t>(curr_cap_ptr);
        return true;
    });
    for(std::size_t i = 0; i < pci_bars.size(); ++i)
        pci_bars[i].r.set_write_cb([this, i](auto&, const auto& value) {
            write_bars(value, i);
            return true;
        });

    for(std::uint32_t i = 0; i < ::pci::PCI_NUM_BARS; i++) {
        m_bars[i].barno = i;
        m_bars[i].size = 0;
        m_bars[i].is_implemented = false;
    }

    if(pcie) {
        m_pcie = new cap_pcie("pci_cap_pcie");
        m_pm = new cap_pm("pci_cap_pm", ::pci::PCI_PM_CAP_VER_1_2);
    }
}

device::~device() {
    if(m_pcie)
        delete m_pcie;
    if(m_pm)
        delete m_pm;
    if(m_msi)
        delete m_msi;
    if(m_msix)
        delete m_msix;
}

void device::reset_start() {
    scc::resetable::reset_start();
    cfg_regs.reset_start();
}

void device::reset_stop() {
    scc::resetable::reset_stop();
    cfg_regs.reset_stop();
}

bool device::has_registers(unsigned int as) const {
    auto it = m_registers.find(as);
    return it != m_registers.end() && !it->second.empty();
}

unsigned int device::forward_to_regs(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& info, unsigned int as,
                                     sc_core::sc_time& delay) {
    unsigned int bytes = 0;
    auto it = m_registers.find(as);
    if(it != m_registers.end())
        bytes = it->second.receive(tx, info.is_debug, endian.get_value() != pcie::details::host_endian(), delay, [&delay] {
            sc_core::wait(delay);
            delay = sc_core::SC_ZERO_TIME;
        });
    if(as != pcie::details::PCIE_AS_GLOBAL && tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
        bytes += forward_to_regs(tx, info, pcie::details::PCIE_AS_GLOBAL, delay);
    return bytes;
}

unsigned int device::receive(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& info, unsigned int as) {
    if(!tx.get_data_ptr() || !tx.get_data_length() || tx.get_address() > pcie::details::U64_MAX - (tx.get_data_length() - 1)) {
        tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
        return 0;
    }
    if(tx.get_streaming_width() && tx.get_streaming_width() != tx.get_data_length()) {
        tx.set_response_status(tlm::TLM_BURST_ERROR_RESPONSE);
        return 0;
    }
    if(tx.get_byte_enable_ptr() || tx.get_byte_enable_length()) {
        tx.set_response_status(tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
        return 0;
    }
    if(!tx.is_read() && !tx.is_write()) {
        tx.set_response_status(tlm::TLM_COMMAND_ERROR_RESPONSE);
        return 0;
    }
    sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
    const auto bytes = forward_to_regs(tx, info, as, delay);
    if(!info.is_debug && delay != sc_core::SC_ZERO_TIME)
        wait(delay); // The PCI protocol has no annotated-delay return argument.
    if(tx.get_response_status() != tlm::TLM_INCOMPLETE_RESPONSE)
        return bytes;
    const pcie::details::range address(tx);
    auto status = tx.is_read() ? read(address, tx.get_data_ptr(), info, as) : write(address, tx.get_data_ptr(), info, as);
    tx.set_response_status(status == tlm::TLM_INCOMPLETE_RESPONSE ? tlm::TLM_ADDRESS_ERROR_RESPONSE : status);
    return tx.is_response_ok() ? tx.get_data_length() : 0;
}

void device::reset() {
    reset_start();
    reset_stop();
    cfg_regs.reset();

    for(auto& bar : m_bars) {
        bar.set_addr(::pci::PCI_BAR_UNMAPPED & ~(bar.size - 1), bar.is_64bit ? ::pci::PCI_BAR_UNMAPPED : 0u);
    }

    update_bars();
    update_irqs();

    if(m_msix)
        m_msix->reset();
}

void device::pci_declare_bar(int barno, std::uint64_t size, std::uint32_t type) {
    bool is_io = type & ::pci::PCI_BAR_IO;
    bool is_64 = type & ::pci::PCI_BAR_64;
    bool is_prefetch = type & ::pci::PCI_BAR_PREFETCH;
    int maxbar = is_64 ? ::pci::PCI_NUM_BARS - 1 : ::pci::PCI_NUM_BARS;

    SCC_PCIE_ERROR_ON(is_io && is_64, "IO BAR cannot be 64 bit");
    SCC_PCIE_ERROR_ON(is_io && is_prefetch, "cannot prefetch IO BAR");
    SCC_PCIE_ERROR_ON(barno < 0 || barno >= maxbar, "barno %d out of bounds", barno);

    m_bars[barno].size = size;
    m_bars[barno].is_io = is_io;
    m_bars[barno].is_64bit = is_64;
    m_bars[barno].is_prefetch = is_prefetch;
    m_bars[barno].set_addr(::pci::PCI_BAR_UNMAPPED & ~(size - 1), is_64 ? ::pci::PCI_BAR_UNMAPPED : 0u);
    m_bars[barno].host = nullptr;
    m_bars[barno].is_implemented = true;

    if(is_64)
        m_bars[barno + 1].is_implemented = true;
}

void device::pci_declare_pm_cap(std::uint16_t pm_caps) {
    auto guard = scc::get_hierarchy_scope(this);
    SCC_PCIE_ERROR_ON(m_pm, "pci_cap_pm already declared");
    m_pm = new cap_pm("pci_cap_pm", pm_caps);
}

void device::pci_declare_msi_cap(std::uint16_t msi_ctrl) {
    auto guard = scc::get_hierarchy_scope(this);
    SCC_PCIE_ERROR_ON(m_msi, "pci_cap_msi already declared");
    m_msi = new cap_msi("pci_cap_msi", msi_ctrl);
#if IEEE_1666_SYSTEMC < 202301L
    SC_HAS_PROCESS(device);
#endif
    SC_THREAD(msi_process);
}

void device::pci_declare_msix_cap(std::uint32_t bar, std::size_t nvec, std::uint32_t offset) {
    auto guard = scc::get_hierarchy_scope(this);
    SCC_PCIE_ERROR_ON(m_msix, "pci_cap_msix already declared");
    m_msix = new cap_msix("pci_cap_msix", bar, nvec, offset);
#if IEEE_1666_SYSTEMC < 202301L
    SC_HAS_PROCESS(device);
#endif
    SC_THREAD(msix_process);
}

void device::pci_interrupt(bool state, unsigned int vector) {
    if(msix_enabled())
        msix_interrupt(state, vector);
    else if(msi_enabled())
        msi_interrupt(state, vector);
    else
        pci_legacy_interrupt(state);
}

void device::msi_interrupt(bool state, unsigned int vector) {
    SCC_PCIE_ERROR_ON(!m_msi, "not capable of sending MSIs");
    if(!msi_enabled() || !(pci_command.v & PCI_COMMAND_MMIO))
        return;

    m_msi->set_pending(vector, state);

    if(!m_msi->is_masked(vector) && m_msi->is_pending(vector))
        m_msi_notify.notify(sc_core::SC_ZERO_TIME);
}

void device::msix_interrupt(bool state, unsigned int vector) {
    SCC_PCIE_ERROR_ON(!m_msix, "not capable of sending MSIXs");
    if(!msix_enabled() || !(pci_command.v & PCI_COMMAND_MMIO))
        return;

    m_msix->set_pending(vector, state);

    if(!m_msix->is_masked(vector) && m_msix->is_pending(vector))
        m_msix_notify.notify(sc_core::SC_ZERO_TIME);
}

void device::pci_legacy_interrupt(bool state) {
    if(state)
        pci_status.v |= PCI_STATUS_IRQ;
    else
        pci_status.v &= ~PCI_STATUS_IRQ;

    update_irqs();
}

void device::pci_bypass_cfgro(bool enable) { cfg_regs.bypass_cfgro(enable); }

void device::pci_transport(const ::pci::pci_target_socket& sck, ::pci::pci_payload& pci) {
    tlm::tlm_generic_payload tx;
    tlm::tlm_command cmd = ::pci::pci_translate_command(pci.command);
    pcie::details::tx_setup(tx, cmd, pci.addr, &pci.data, pci.size);
    if(pci.space >= ::pci::PCI_AS_BAR0 && pci.space <= ::pci::PCI_AS_BAR5)
        tx.set_dmi_allowed(m_bars[pci.space - ::pci::PCI_AS_BAR0].is_prefetch && bar_out[pci.space - ::pci::PCI_AS_BAR0].size() != 0);
    if(pci.space == ::pci::PCI_AS_CFG) {
        if(pci.debug)
            m_cfg_out->transport_dbg(tx);
        else {
            sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
            m_cfg_out->b_transport(tx, delay);
            if(delay != sc_core::SC_ZERO_TIME)
                wait(delay);
        }
    } else
        receive(tx, pci.debug ? pcie::details::SBI_DEBUG : pcie::details::SBI_NONE, pci.space);
    pci.response = ::pci::pci_translate_response(tx.get_response_status());
    pci.dmihint = tx.is_dmi_allowed();
}

bool device::pci_get_dmi_ptr(const ::pci::pci_target_socket& socket, const ::pci::pci_payload& tx, tlm::tlm_dmi& dmi) {
    if(tx.space < ::pci::PCI_AS_BAR0 || tx.space > ::pci::PCI_AS_BAR5)
        return false;

    const auto barno = tx.space - ::pci::PCI_AS_BAR0;
    const auto& bar = m_bars[barno];
    // Internal registers and MSI-X structures must not be bypassed by DMI.
    if(!bar.is_prefetch || !bar.size || !bar_out[barno].size() || tx.addr >= bar.size ||
       (has_registers(tx.space) || has_registers(pcie::details::PCIE_AS_GLOBAL)) ||
       (m_msix && (m_msix->tbl_as == tx.space || m_msix->pba_as == tx.space)))
        return false;

    tlm::tlm_generic_payload query;
    pcie::details::tx_setup(query, ::pci::pci_translate_command(tx.command), tx.addr, nullptr, tx.size);
    if(!bar_out[barno]->get_direct_mem_ptr(query, dmi) || dmi.get_start_address() > tx.addr || dmi.get_end_address() < tx.addr)
        return false;
    dmi.set_end_address(std::min<std::uint64_t>(dmi.get_end_address(), bar.size - 1));
    return true;
}

void device::invalidate_bar_dmi(int barno, sc_dt::uint64 start, sc_dt::uint64 end) {
    const auto& bar = m_bars[barno];
    if(!bar.size || bar.addr == ::pci::PCI_BAR_UNMAPPED || start >= bar.size || start > end)
        return;
    end = std::min<sc_dt::uint64>(end, bar.size - 1);
    for(auto* socket : get_pci_target_sockets())
        (*socket)->pci_dmi_invalidate(barno, start, end);
}

tlm::tlm_response_status device::transport_bar(tlm::tlm_command command, const pcie::details::range& addr, void* data,
                                               const pcie::details::tlm_sbi& info, unsigned int as) {
    if(as < ::pci::PCI_AS_BAR0 || as > ::pci::PCI_AS_BAR5)
        return tlm::TLM_INCOMPLETE_RESPONSE;
    const auto barno = as - ::pci::PCI_AS_BAR0;
    if(!bar_out[barno].size())
        return tlm::TLM_INCOMPLETE_RESPONSE;
    if(addr.end >= m_bars[barno].size)
        return tlm::TLM_ADDRESS_ERROR_RESPONSE;
    tlm::tlm_generic_payload tx;
    pcie::details::tx_setup(tx, command, addr.start, data, addr.length());
    pcie::details::tx_set_sbi(tx, info);
    if(info.is_debug) {
        const auto bytes = bar_out[barno]->transport_dbg(tx);
        if(bytes != addr.length() && tx.get_response_status() >= tlm::TLM_INCOMPLETE_RESPONSE)
            tx.set_response_status(tlm::TLM_GENERIC_ERROR_RESPONSE);
        else if(bytes == addr.length() && tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
            tx.set_response_status(tlm::TLM_OK_RESPONSE);
    } else {
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        bar_out[barno]->b_transport(tx, delay);
        // The PCI transport interface has no delay argument.
        if(delay != sc_core::SC_ZERO_TIME)
            wait(delay);
    }
    return tx.get_response_status();
}

tlm::tlm_response_status device::read(const pcie::details::range& addr, void* data, const pcie::details::tlm_sbi& info, unsigned int as) {
    if(m_msix && m_msix->tbl_as == as && addr.overlaps(m_msix->tbl))
        return m_msix->read_tbl(addr, data);
    if(m_msix && m_msix->pba_as == as && addr.overlaps(m_msix->pba))
        return m_msix->read_pba(addr, data);
    const auto status = transport_bar(tlm::TLM_READ_COMMAND, addr, data, info, as);
    if(status != tlm::TLM_INCOMPLETE_RESPONSE)
        return status;
    return tlm::TLM_INCOMPLETE_RESPONSE;
}

tlm::tlm_response_status device::write(const pcie::details::range& addr, const void* data, const pcie::details::tlm_sbi& info,
                                       unsigned int as) {
    if(m_msix && m_msix->tbl_as == as && addr.overlaps(m_msix->tbl))
        return m_msix->write_tbl(addr, data);
    if(m_msix && m_msix->pba_as == as && addr.overlaps(m_msix->pba))
        return m_msix->write_pba(addr, data);
    const auto status = transport_bar(tlm::TLM_WRITE_COMMAND, addr, const_cast<void*>(data), info, as);
    if(status != tlm::TLM_INCOMPLETE_RESPONSE)
        return status;
    return tlm::TLM_INCOMPLETE_RESPONSE;
}

void device::msi_send(unsigned int vector) {
    std::uint32_t vmask = m_msi->num_vectors() - 1;
    std::uint32_t msi_data = (m_msi->msi_data->v & ~vmask) | (vector & vmask);
    std::uint64_t msi_addr = m_msi->msi_addr->v;

    if(m_msi->is_64bit())
        msi_addr |= (std::uint64_t)(std::uint32_t)m_msi->msi_addr_hi->v << 32;

    if(!pci_dma_write(msi_addr, sizeof(msi_data), &msi_data))
        SCCWARN(name()) << fmt::sprintf("DMA error while sending MSI%u", vector);
}

void device::msi_process() {
    while(true) {
        wait(m_msi_notify);
        for(unsigned int vec = 0; vec < m_msi->num_vectors(); vec++) {
            if(m_msi->is_pending(vec) && !m_msi->is_masked(vec)) {
                m_msi->set_pending(vec, false);
                msi_send(vec);
            }
        }
    }
}

void device::msix_send(unsigned int vector) {
    if(vector >= m_msix->num_vectors)
        SCC_PCIE_ERROR("MSIX vector out of bounds: %u", vector);

    std::uint32_t msix_data = m_msix->msix_table[vector].data;
    std::uint64_t msix_addr = m_msix->msix_table[vector].addr;

    if(!pci_dma_write(msix_addr, sizeof(msix_data), &msix_data))
        SCCWARN(name()) << fmt::sprintf("DMA error while sending MSIX%u", vector);
}

void device::msix_process() {
    while(true) {
        wait(m_msix_notify);
        for(unsigned int vec = 0; vec < m_msix->num_vectors; vec++) {
            if(m_msix->is_pending(vec) && !m_msix->is_masked(vec)) {
                m_msix->set_pending(vec, false);
                msix_send(vec);
            }
        }
    }
}

void device::write_bars(std::uint32_t val, std::size_t barno) {
    if(!m_bars[barno].is_implemented)
        return;

    pci_bars[barno].v = val;
    update_bars();
}

void device::write_command(std::uint16_t val) {
    std::uint16_t mask =
        PCI_COMMAND_IO | PCI_COMMAND_MMIO | PCI_COMMAND_BUS_MASTER | PCI_COMMAND_PARITY | PCI_COMMAND_SERR | PCI_COMMAND_NO_IRQ;

    if(!pcie) {
        mask |= PCI_COMMAND_SPECIAL | PCI_COMMAND_INVALIDATE | PCI_COMMAND_PALETTE | PCI_COMMAND_WAIT | PCI_COMMAND_FAST_B2B;
    }

    pci_command.v = val & mask;
    update_irqs();
    update_bars();
}

void device::write_status(std::uint16_t val) {
    std::uint16_t mask = PCI_STATUS_MASTER_PARITY_ERROR | PCI_STATUS_TX_TARGET_ABORT | PCI_STATUS_RX_TARGET_ABORT |
                         PCI_STATUS_RX_MASTER_ABORT | PCI_STATUS_TX_SYSTEM_ERROR | PCI_STATUS_PARITY_ERROR;
    pci_status.v &= ~(val & mask);
}

void device::write_pm_ctrl(std::uint32_t val) {
    std::uint32_t mask = ::pci::PCI_PM_CTRL_PSTATE_D3H;
    if(!(val & ::pci::PCI_PM_CTRL_PME))
        mask |= ::pci::PCI_PM_CTRL_PME_ENABLE;
    m_pm->pm_ctrl->v = (m_pm->pm_ctrl->v & ~mask) | (val & mask);
}

void device::write_msi_ctrl(std::uint16_t val) {
    std::size_t num_vectors = (val & ::pci::PCI_MSI_QSIZE) >> 4;
    if(num_vectors > m_msi->max_vectors()) {
        SCCWARN(name()) << fmt::sprintf("exceeding max MSI vectors %zu", num_vectors);
        num_vectors = m_msi->max_vectors();

        val = (val & ~::pci::PCI_MSI_QSIZE) | num_vectors << 4;
    }

    std::uint16_t mask = ::pci::PCI_MSI_ENABLE | ::pci::PCI_MSI_QSIZE;
    if(is_bypassing_cfgro())
        mask = 0xffff;

    m_msi->msi_control->v = (m_msi->msi_control->v & ~mask) | (val & mask);
}

void device::write_msi_addr(std::uint32_t val) { m_msi->msi_addr->v = val & ~0x3; }

void device::write_msi_mask(std::uint32_t val) {
    m_msi->msi_mask->v = val & ((1ull << m_msi->num_vectors()) - 1);
    m_msi_notify.notify(sc_core::SC_ZERO_TIME);
}

void device::write_msix_ctrl(std::uint16_t val) {
    std::uint64_t mask = ::pci::PCI_MSIX_ENABLE | ::pci::PCI_MSIX_ALL_MASKED;
    if(is_bypassing_cfgro())
        mask = 0xffffffffffffffff;

    m_msix->msix_control->v = (m_msix->msix_control->v & ~mask) | (val & mask);
    m_msix_notify.notify(sc_core::SC_ZERO_TIME);
}

void device::update_bars() {
    for(unsigned int barno = 0; barno < ::pci::PCI_NUM_BARS; barno++) {
        ::pci::pci_bar* bar = m_bars + barno;
        if(bar->size == 0)
            continue;

        pci_bars[barno].v &= bar->mask();
        if(bar->is_io)
            pci_bars[barno].v |= ::pci::PCI_BAR_IO;
        if(bar->is_64bit)
            pci_bars[barno].v |= ::pci::PCI_BAR_64;
        if(bar->is_prefetch)
            pci_bars[barno].v |= ::pci::PCI_BAR_PREFETCH;

        std::uint64_t addr = pci_bars[barno].v & bar->mask();
        if(bar->is_64bit)
            addr |= (std::uint64_t)pci_bars[barno + 1].v << 32;
        if(!(pci_command.v & PCI_COMMAND_IO) && bar->is_io)
            addr = ::pci::PCI_BAR_UNMAPPED;
        if(!(pci_command.v & PCI_COMMAND_MMIO) && !bar->is_io)
            addr = ::pci::PCI_BAR_UNMAPPED;

        if(addr == bar->addr)
            continue;

        bar->addr = addr;

        if(bar->addr == ::pci::PCI_BAR_UNMAPPED) {
            SCCDEBUG(name()) << fmt::sprintf("unmapping BAR%d", barno);
            pci_bar_unmap(barno);
        } else {
            SCCDEBUG(name()) << fmt::sprintf("mapping BAR%d to %s 0x%llx..0x%llx", barno, bar->is_io ? "IO" : "MMIO", bar->addr,
                                             bar->addr + bar->size - 1);
            pci_bar_map(m_bars[barno]);
        }
    }
}

void device::update_irqs() {
    ::pci::pci_irq irq = ::pci::PCI_IRQ_NONE;
    bool suppressed = pci_command.v & PCI_COMMAND_NO_IRQ;

    if((pci_status.v & PCI_STATUS_IRQ) && !suppressed)
        irq = (::pci::pci_irq)(std::uint8_t)pci_int_pin.v;

    if(irq == m_irq)
        return;

    if(m_irq != ::pci::PCI_IRQ_NONE)
        ::pci::pci_target::pci_interrupt(m_irq, false);

    m_irq = irq;

    if(m_irq != ::pci::PCI_IRQ_NONE)
        ::pci::pci_target::pci_interrupt(m_irq, true);
}

} // namespace pci
} // namespace scc
