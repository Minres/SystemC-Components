// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#ifndef SCC_PCIE_PCI_DEVICE_H
#define SCC_PCIE_PCI_DEVICE_H

#include "details/component.h"
#include "details/range.h"
#include "details/register_map.h"
#include "details/tlm_sbi.h"
#include "details/types.h"
#include <array>
#include <cstring>
#include <memory>
#include <pci/pci.h>
#include <scc/register.h>
#include <scc/tlm_target.h>
#include <scc/utilities.h>
#include <systemc>
#include <tlm>
#include <tlm_utils/simple_initiator_socket.h>
#include <tlm_utils/simple_target_socket.h>
#include <unordered_map>

namespace scc {
namespace pci {

class device;

struct capability {
    const std::string name;
    std::vector<scc::resource_access_if*> registers;
    device* dev;

    scc::sc_register_w_storage<std::uint8_t>* cap_id;
    scc::sc_register_w_storage<std::uint8_t>* nxt_ptr;

    capability(const std::string& nm, ::pci::pci_cap_id cap_id);
    virtual ~capability();

    template <typename T> scc::sc_register_w_storage<T>* new_cap_reg(const std::string& nm, T v, ::pci::pci_access rw);

    template <typename T> scc::sc_register_w_storage<T>* new_cap_reg_ro(const std::string& nm, T val) {
        return new_cap_reg<T>(nm, val, ::pci::PCI_ACCESS_READ);
    }

    template <typename T> scc::sc_register_w_storage<T>* new_cap_reg_rw(const std::string& nm, T val) {
        return new_cap_reg<T>(nm, val, ::pci::PCI_ACCESS_READ_WRITE);
    }
};

struct cap_pm : capability {
    scc::sc_register_w_storage<std::uint16_t>* pm_caps;
    scc::sc_register_w_storage<std::uint32_t>* pm_ctrl;

    cap_pm(const std::string& nm, std::uint16_t caps);
    virtual ~cap_pm() = default;
};

struct cap_msi : capability {
    scc::sc_register_w_storage<std::uint16_t>* msi_control;
    scc::sc_register_w_storage<std::uint32_t>* msi_addr;
    scc::sc_register_w_storage<std::uint32_t>* msi_addr_hi;
    scc::sc_register_w_storage<std::uint16_t>* msi_data;
    scc::sc_register_w_storage<std::uint32_t>* msi_mask;
    scc::sc_register_w_storage<std::uint32_t>* msi_pending;

    std::size_t max_vectors() const { return 1ull << ((msi_control->v >> 1) & 7); }
    std::size_t num_vectors() const { return 1ull << ((msi_control->v >> 4) & 7); }

    bool is_enabled() const { return msi_control->v & ::pci::PCI_MSI_ENABLE; }
    bool is_64bit() const { return msi_control->v & ::pci::PCI_MSI_64BIT; }
    bool is_vector() const { return msi_control->v & ::pci::PCI_MSI_VECTOR; }

    bool is_masked(unsigned int vector) const { return msi_mask ? (msi_mask->v >> vector) & 1u : false; }

    bool is_pending(unsigned int vector) const { return msi_pending ? (msi_pending->v >> vector) & 1u : false; }

    void set_pending(unsigned int vector, bool set = true);

    cap_msi(const std::string& nm, std::uint16_t msi_control);
    virtual ~cap_msi() = default;
};

struct cap_msix : capability {
    pcie::details::range tbl;
    pcie::details::range pba;

    unsigned int tbl_as;
    unsigned int pba_as;

    std::size_t num_vectors;

    struct msix_entry {
        std::uint64_t addr;
        std::uint32_t data;
        std::uint32_t ctrl;
    };

    msix_entry* msix_table;

    std::uint32_t* msix_pba;

    scc::sc_register_w_storage<std::uint16_t>* msix_control;
    scc::sc_register_w_storage<std::uint32_t>* msix_bir_off;
    scc::sc_register_w_storage<std::uint32_t>* msix_pba_off;

    bool is_enabled() const { return msix_control->v & ::pci::PCI_MSIX_ENABLE; }

    bool is_masked(unsigned int vector) const {
        return (msix_control->v & ::pci::PCI_MSIX_ALL_MASKED) || (msix_table[vector].ctrl & ::pci::PCI_MSIX_MASKED);
    }

    bool is_pending(unsigned int vector) const { return (msix_pba[vector / 32] >> (vector % 32)) & 1; }

    void set_masked(unsigned int vector, bool set = true);
    void set_pending(unsigned int vector, bool set = true);

    cap_msix(const std::string& nm, std::uint32_t bar, std::size_t nvec, std::uint32_t offset = 0);
    virtual ~cap_msix();
    void reset();
    void update();

    tlm::tlm_response_status read_tbl(const pcie::details::range& addr, void* data);
    tlm::tlm_response_status write_tbl(const pcie::details::range& addr, const void* data);

    tlm::tlm_response_status read_pba(const pcie::details::range& addr, void* data);
    tlm::tlm_response_status write_pba(const pcie::details::range& addr, const void* data);
};

struct cap_pcie : capability {
    scc::sc_register_w_storage<std::uint16_t>* flags;

    scc::sc_register_w_storage<std::uint32_t>* dev_cap;
    scc::sc_register_w_storage<std::uint16_t>* dev_ctl;
    scc::sc_register_w_storage<std::uint16_t>* dev_sts;

    scc::sc_register_w_storage<std::uint32_t>* link_cap;
    scc::sc_register_w_storage<std::uint16_t>* link_ctl;
    scc::sc_register_w_storage<std::uint16_t>* link_sts;

    scc::sc_register_w_storage<std::uint32_t>* slot_cap;
    scc::sc_register_w_storage<std::uint16_t>* slot_ctl;
    scc::sc_register_w_storage<std::uint16_t>* slot_sts;

    scc::sc_register_w_storage<std::uint16_t>* root_cap;
    scc::sc_register_w_storage<std::uint16_t>* root_ctl;
    scc::sc_register_w_storage<std::uint32_t>* root_sts;

    scc::sc_register_w_storage<std::uint32_t>* dev_cap2;
    scc::sc_register_w_storage<std::uint16_t>* dev_ctl2;
    scc::sc_register_w_storage<std::uint16_t>* dev_sts2;

    scc::sc_register_w_storage<std::uint32_t>* link_cap2;
    scc::sc_register_w_storage<std::uint16_t>* link_ctl2;
    scc::sc_register_w_storage<std::uint16_t>* link_sts2;

    scc::sc_register_w_storage<std::uint32_t>* slot_cap2;
    scc::sc_register_w_storage<std::uint16_t>* slot_ctl2;
    scc::sc_register_w_storage<std::uint16_t>* slot_sts2;

    cap_pcie(const std::string& nm);
    virtual ~cap_pcie() = default;
};

/** Configuration-space register bank dispatched through the SCC TLM target. */
class configuration_registers : public scc::tlm_target<scc::LT>, public scc::resetable {
    sc_core::sc_time m_clock = sc_core::SC_ZERO_TIME;
    pcie::details::register_map m_registers;
    unsigned int access(tlm::tlm_generic_payload& tx, bool debug, sc_core::sc_time& delay);
    std::vector<std::shared_ptr<void>> m_cap_registers;
    std::function<bool()> m_big_endian;
    bool m_bypass_cfgro = false;

public:
    scc::sc_register_w_storage<std::uint16_t> pci_vendor_id;
    scc::sc_register_w_storage<std::uint16_t> pci_device_id;
    scc::sc_register_w_storage<std::uint16_t> pci_command;
    scc::sc_register_w_storage<std::uint16_t> pci_status;
    scc::sc_register_w_storage<std::uint32_t> pci_class;
    scc::sc_register_w_storage<std::uint8_t> pci_cache_line;
    scc::sc_register_w_storage<std::uint8_t> pci_latency_timer;
    scc::sc_register_w_storage<std::uint8_t> pci_header_type;
    scc::sc_register_w_storage<std::uint8_t> pci_bist;
    std::array<scc::sc_register_w_storage<std::uint32_t>, ::pci::PCI_NUM_BARS> pci_bars;
    scc::sc_register_w_storage<std::uint16_t> pci_subvendor_id;
    scc::sc_register_w_storage<std::uint16_t> pci_subdevice_id;
    scc::sc_register_w_storage<std::uint8_t> pci_cap_ptr;
    scc::sc_register_w_storage<std::uint8_t> pci_int_line;
    scc::sc_register_w_storage<std::uint8_t> pci_int_pin;
    scc::sc_register_w_storage<std::uint8_t> pci_min_grant;
    scc::sc_register_w_storage<std::uint8_t> pci_max_latency;
    scc::sc_register_w_storage<std::uint32_t> pcie_xcap;

    configuration_registers(const ::pci::pci_config& config, bool pcie, std::function<bool()> big_endian);

    template <typename DATATYPE>
    void map(scc::sc_register_w_storage<DATATYPE>& reg, std::uint64_t offset, ::pci::pci_access access, bool sync) {
        addResource(reg.r, offset);
        reg.r.enable_side_effect = false;
        m_registers.add(reg.r, offset, access, false, sync);
    }

    template <typename T>
    scc::sc_register_w_storage<T>* new_register(const std::string& name, T value, std::uint64_t offset, ::pci::pci_access access) {
        auto reg = std::make_shared<scc::sc_register_w_storage<T>>(name.c_str(), value, *this);
        auto* result = reg.get();
        map(*result, offset, access, pcie::details::is_write_allowed(access));
        m_cap_registers.push_back(std::move(reg));
        return result;
    }

    void b_tranport_cb(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) override;
    unsigned int tranport_dbg_cb(tlm::tlm_generic_payload& tx) override;
    void reset_start() override {
        _in_reset = true;
        m_registers.reset();
    }
    void reset_stop() override { _in_reset = false; }
    void reset() {
        reset_start();
        reset_stop();
    }
    void bypass_cfgro(bool enable) { m_bypass_cfgro = enable; }
    bool is_bypassing_cfgro() const { return m_bypass_cfgro; }
};

/**
 * @brief Base model for a PCI or PCI Express endpoint function.
 *
 * Implements configuration registers, BAR programming, capability lists,
 * legacy interrupts, MSI, MSI-X, and socket-backed BAR accesses. PCI Express
 * mode also creates PCI Express and power-management capabilities.
 *
 * Derived models declare one or more ::pci::pci_target_socket members and
 * connect them to a host. During construction, declare BARs and optional
 * capabilities, then add registers in the corresponding PCI_AS_BARn address
 * spaces or bind BAR initiator sockets. Override read()/write() for custom device
 * behavior, preserving the base implementation for MSI-X and BAR forwarding.
 *
 * Bind the inherited clk and rst inputs to the platform clock-period signal
 * and reset source. DMA helpers inherited from ::pci::pci_target reach system
 * memory through the connected host.
 *
 * @see host
 */
class device : public pcie::details::component, public scc::resetable, public ::pci::pci_target {
    friend struct capability;
    friend struct cap_pm;
    friend struct cap_msi;
    friend struct cap_msix;

    std::unordered_map<unsigned int, pcie::details::register_map> m_registers;
    unsigned int forward_to_regs(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& info, unsigned int as,
                                 sc_core::sc_time& delay);

public:
    cci::cci_param<pcie::details::endianess> endian;
    void set_little_endian() { endian = pcie::details::ENDIAN_LITTLE; }
    void set_big_endian() { endian = pcie::details::ENDIAN_BIG; }
    bool is_big_endian() const { return endian.get_value() == pcie::details::ENDIAN_BIG; }

    template <typename T>
    void add_register(scc::sc_register_w_storage<T>& reg, std::uint64_t offset, unsigned int as = pcie::details::PCIE_AS_DEFAULT,
                      ::pci::pci_access access = ::pci::PCI_ACCESS_READ_WRITE, bool sync_read = false, bool sync_write = false) {
        m_registers[as].add(reg.r, offset, access, sync_read, sync_write);
    }
    bool has_registers(unsigned int as) const;
    virtual unsigned int receive(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& info, unsigned int as);
    void reset_start() override;
    void reset_stop() override { _in_reset = false; }

    //! Bits in the standard PCI command register.
    enum pci_command_bits : std::uint16_t {
        PCI_COMMAND_IO = pcie::details::bit(0),
        PCI_COMMAND_MMIO = pcie::details::bit(1),
        PCI_COMMAND_BUS_MASTER = pcie::details::bit(2),
        PCI_COMMAND_SPECIAL = pcie::details::bit(3),
        PCI_COMMAND_INVALIDATE = pcie::details::bit(4),
        PCI_COMMAND_PALETTE = pcie::details::bit(5),
        PCI_COMMAND_PARITY = pcie::details::bit(6),
        PCI_COMMAND_WAIT = pcie::details::bit(7),
        PCI_COMMAND_SERR = pcie::details::bit(8),
        PCI_COMMAND_FAST_B2B = pcie::details::bit(9),
        PCI_COMMAND_NO_IRQ = pcie::details::bit(10),
    };

    //! Bits in the standard PCI status register.
    enum pci_status_bits : std::uint16_t {
        PCI_STATUS_IRQ = pcie::details::bit(3),
        PCI_STATUS_CAPABILITY_LIST = pcie::details::bit(4),
        PCI_STATUS_66MHZ_CAPABLE = pcie::details::bit(5),
        PCI_STATUS_FAST_B2B = pcie::details::bit(7),
        PCI_STATUS_MASTER_PARITY_ERROR = pcie::details::bit(8),
        PCI_STATUS_TX_TARGET_ABORT = pcie::details::bit(11),
        PCI_STATUS_RX_TARGET_ABORT = pcie::details::bit(12),
        PCI_STATUS_RX_MASTER_ABORT = pcie::details::bit(13),
        PCI_STATUS_TX_SYSTEM_ERROR = pcie::details::bit(14),
        PCI_STATUS_PARITY_ERROR = pcie::details::bit(15),
    };

    //! Return the initial status bits for the selected bus mode.
    constexpr std::uint16_t pci_status_init(bool pcie) {
        return pcie ? PCI_STATUS_CAPABILITY_LIST : PCI_STATUS_CAPABILITY_LIST | PCI_STATUS_66MHZ_CAPABLE | PCI_STATUS_FAST_B2B;
    }

    /** Application sends messages here using pci_message_extension and GP bytes.
     * Native blocking transport only; no debug, DMI, or B/NB conversion. */
    tlm_utils::simple_target_socket_optional<device, scc::LT> message_in{"message_in"};
    /** Received messages leave through this optional standard TLM socket. */
    tlm_utils::simple_initiator_socket_optional<device, scc::LT> message_out{"message_out"};
    void send_message(::pci::pci_message&, sc_core::sc_time&);
    void send_message(const ::pci::pci_target_socket&, ::pci::pci_message&, sc_core::sc_time&);

    /** Optional downstream sockets, indexed by BAR number (0 through 5).
     * Bind bar_out[n] to a memory or peripheral target. Addresses are relative
     * to the BAR; registers and MSI-X structures are handled internally first.
     * For a 64-bit BAR, bind only its lower-numbered slot.
     */
    sc_core::sc_vector<tlm_utils::simple_initiator_socket_tagged_optional<device, scc::LT>> bar_out;

    //! Select PCI Express mode; initialized from the supplied PCI configuration.
    cci::cci_param<bool> pcie;

    /** @name Configuration-space registers
     * Register reset values originate from the constructor configuration and
     * may be overridden with CCI presets before construction.
     * @{ */
    configuration_registers cfg_regs;
    scc::sc_register_w_storage<std::uint16_t>& pci_vendor_id;
    scc::sc_register_w_storage<std::uint16_t>& pci_device_id;
    scc::sc_register_w_storage<std::uint16_t>& pci_command;
    scc::sc_register_w_storage<std::uint16_t>& pci_status;
    scc::sc_register_w_storage<std::uint32_t>& pci_class;
    scc::sc_register_w_storage<std::uint8_t>& pci_cache_line;
    scc::sc_register_w_storage<std::uint8_t>& pci_latency_timer;
    scc::sc_register_w_storage<std::uint8_t>& pci_header_type;
    scc::sc_register_w_storage<std::uint8_t>& pci_bist;
    std::array<scc::sc_register_w_storage<std::uint32_t>, ::pci::PCI_NUM_BARS>& pci_bars;
    scc::sc_register_w_storage<std::uint16_t>& pci_subvendor_id;
    scc::sc_register_w_storage<std::uint16_t>& pci_subdevice_id;
    scc::sc_register_w_storage<std::uint8_t>& pci_cap_ptr;
    scc::sc_register_w_storage<std::uint8_t>& pci_int_line;
    scc::sc_register_w_storage<std::uint8_t>& pci_int_pin;
    scc::sc_register_w_storage<std::uint8_t>& pci_min_grant;
    scc::sc_register_w_storage<std::uint8_t>& pci_max_latency;
    scc::sc_register_w_storage<std::uint32_t>& pcie_xcap;
    /** @} */

    //! Configuration offset of the most recently declared capability.
    std::size_t curr_cap_ptr;
    //! Next configuration offset available for capability registers.
    std::size_t curr_cap_off;

    /**
     * @brief Construct the endpoint configuration space.
     * @param name SystemC module name.
     * @param config Bus mode, identification fields, class code, and interrupt pin.
     */
    device(const sc_core::sc_module_name& name, const ::pci::pci_config& config);
    virtual ~device();
    const char* kind() const override { return "scc::pci::device"; }
    //! Restore register defaults, reset MSI-X state, and update BAR mappings.
    virtual void reset() override;

    /**
     * @brief Declare an implemented BAR during model construction.
     * @param barno BAR index (0 through 5); a 64-bit BAR consumes the next slot too.
     * @param size BAR size in bytes; must be a nonzero power of two.
     * @param type Combination of PCI_BAR_IO, PCI_BAR_64, and PCI_BAR_PREFETCH flags.
     *
     * Bind bar_out[barno] to serve accesses through TLM, or use registers and
     * custom handlers. Prefetchable BARs forward downstream DMI grants.
     */
    void pci_declare_bar(int barno, std::uint64_t size, std::uint32_t type);

    /**
     * @brief Add power-management capability registers during construction.
     * @param pm_caps Power-management capability flags.
     * @note PCI Express mode already declares this capability automatically.
     */
    void pci_declare_pm_cap(std::uint16_t pm_caps);
    /**
     * @brief Add MSI registers and start the MSI delivery process.
     * @param msi_ctrl Capability flags defining supported vectors, address width,
     * and optional per-vector masking.
     */
    void pci_declare_msi_cap(std::uint16_t msi_ctrl);
    /**
     * @brief Add MSI-X registers, table storage, and its delivery process.
     * @param bar Previously declared BAR containing the table and pending bits.
     * @param num_vectors Number of supported vectors (1 through 2048).
     * @param offset Eight-byte-aligned table offset within the BAR.
     *
     * The pending-bit array follows the table. Both structures must fit in
     * the declared BAR and are serviced by the base read()/write() handlers.
     */
    void pci_declare_msix_cap(std::uint32_t bar, std::size_t num_vectors, std::uint32_t offset = 0);

    /**
     * @brief Update an interrupt using MSI-X, MSI, or the legacy pin, in that order.
     * @param state Assert/set pending when true; deassert/clear pending when false.
     * @param vector Message vector index; ignored for legacy interrupts.
     */
    void pci_interrupt(bool state, unsigned int vector = 0);
    //! Assert an interrupt or mark a message vector pending.
    void pci_raise_irq(unsigned int vec = 0) { pci_interrupt(true, vec); }
    //! Deassert an interrupt or clear a message vector pending bit.
    void pci_lower_irq(unsigned int vec = 0) { pci_interrupt(false, vec); }

    //! Return whether an MSI-X capability exists and is enabled by software.
    bool msix_enabled() { return m_msix && m_msix->is_enabled(); }
    //! Update MSI-X pending state and schedule delivery for an unmasked vector.
    void msix_interrupt(bool state, unsigned int vector);

    //! Return whether an MSI capability exists and is enabled by software.
    bool msi_enabled() { return m_msi && m_msi->is_enabled(); }
    //! Update MSI pending state and schedule delivery for an unmasked vector.
    void msi_interrupt(bool state, unsigned int vector);

    //! Update the legacy interrupt status and the configured PCI interrupt pin.
    void pci_legacy_interrupt(bool state);

protected:
    ::pci::pci_bar m_bars[::pci::PCI_NUM_BARS];
    ::pci::pci_irq m_irq;
    cap_pm* m_pm;
    cap_msi* m_msi;
    cap_msix* m_msix;
    cap_pcie* m_pcie;
    sc_core::sc_event m_msi_notify;
    sc_core::sc_event m_msix_notify;
    tlm_utils::simple_initiator_socket<device, scc::LT> m_cfg_out;

    //! Return whether read-only configuration registers are temporarily writable.
    bool is_bypassing_cfgro() const { return cfg_regs.is_bypassing_cfgro(); }
    //! Temporarily enable writes to read-only configuration registers, or restore protection.
    void pci_bypass_cfgro(bool enable);

    using ::pci::pci_target::pci_interrupt;

    void message_b_transport(tlm::tlm_generic_payload&, sc_core::sc_time&);
    tlm::tlm_sync_enum message_nb_transport(tlm::tlm_generic_payload&, tlm::tlm_phase&, sc_core::sc_time&);
    unsigned message_debug(tlm::tlm_generic_payload&);
    bool message_dmi(tlm::tlm_generic_payload&, tlm::tlm_dmi&);
    void pci_receive_message(const ::pci::pci_target_socket&, ::pci::pci_message&, sc_core::sc_time&) override;
    //! Translate a PCI payload into the component transaction and register dispatch path.
    virtual void pci_transport(const ::pci::pci_target_socket& socket, ::pci::pci_payload& tx) override;
    //! Forward DMI queries for prefetchable BARs to the bound target.
    virtual bool pci_get_dmi_ptr(const ::pci::pci_target_socket& socket, const ::pci::pci_payload& tx, tlm::tlm_dmi& dmi) override;

    //! Forward a BAR-relative transaction, consuming annotated delay for PCI.
    tlm::tlm_response_status transport_bar(tlm::tlm_command command, const pcie::details::range& addr, void* data,
                                           const pcie::details::tlm_sbi& info, unsigned int as);
    //! Relay downstream invalidations to all connected PCI hosts.
    void invalidate_bar_dmi(int barno, sc_dt::uint64 start, sc_dt::uint64 end);

    //! Handle MSI-X structures before forwarding to the BAR target.
    virtual tlm::tlm_response_status read(const pcie::details::range& addr, void* data, const pcie::details::tlm_sbi& info,
                                          unsigned int as);
    //! Handle MSI-X structures before forwarding to the BAR target.
    virtual tlm::tlm_response_status write(const pcie::details::range& addr, const void* data, const pcie::details::tlm_sbi& info,
                                           unsigned int as);

    void msi_send(unsigned int vector);
    void msi_process();

    void msix_send(unsigned int vector);
    void msix_process();

    void write_bars(std::uint32_t val, std::size_t barno);

    void write_command(std::uint16_t val);
    void write_status(std::uint16_t val);

    void write_pm_ctrl(std::uint32_t val);

    void write_msi_ctrl(std::uint16_t val);
    void write_msi_addr(std::uint32_t val);
    void write_msi_mask(std::uint32_t val);

    void write_msix_ctrl(std::uint16_t val);

    void update_bars();
    void update_irqs();
};

template <typename T> scc::sc_register_w_storage<T>* capability::new_cap_reg(const std::string& regnm, T val, ::pci::pci_access rw) {
    auto guard = scc::get_hierarchy_scope(dev);
    std::string nm = fmt::sprintf("%s_%s", name.c_str(), regnm.c_str());
    auto* r = dev->cfg_regs.new_register<T>(nm, val, dev->curr_cap_off, rw);
    registers.push_back(&r->r);
    dev->curr_cap_off += r->r.size();
    if(dev->curr_cap_off > 0x100)
        SCC_PCIE_ERROR("out of PCI config space memory");
    return r;
}

} // namespace pci
} // namespace scc

#endif
