// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Adapted from VCML for SCC: namespace, include paths and PCIe support scope.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#ifndef SCC_PCIE_GENERIC_PCI_HOST_H
#define SCC_PCIE_GENERIC_PCI_HOST_H

#include "details/component.h"
#include "details/range.h"
#include "details/tlm_dmi_cache.h"
#include "details/tlm_exmon.h"
#include "details/tlm_sbi.h"
#include "details/types.h"
#include <array>
#include <memory>
#include <pci/pci.h>
#include <systemc>
#include <tlm/scc/signal_initiator_mixin.h>
#include <tlm>
#include <tlm_utils/simple_initiator_socket.h>
#include <tlm_utils/simple_target_socket.h>
#include <unordered_map>

namespace scc {
namespace pci {

/**
 * @brief Bridge between TLM memory transactions and a PCI or PCI Express bus.
 *
 * Configuration accesses through cfg_in select a function on bus zero. MMIO
 * and I/O accesses are routed through the BAR mappings announced by devices
 * connected to pci_out. Device DMA and MSI/MSI-X writes leave through dma_out;
 * legacy interrupt pins are swizzled onto irq_a through irq_d.
 *
 * Bind the inherited clk input to a signal carrying the clock period and rst
 * to a TLM boolean reset source. Bind each initialized MMIO/I/O target socket
 * during elaboration. MMIO/I/O addresses must retain their PCI bus addresses.
 * Unbound or stubbed PCI functions are treated as absent during enumeration.
 *
 * @see device
 */
class host : public pcie::details::component, public ::pci::pci_initiator {
private:
    struct pci_mapping {
        std::uint32_t devno;
        std::uint32_t limit;
        int barno;
        unsigned int space;
        pcie::details::range addr;

        mutable bool dmi;

        bool is_valid() const { return barno >= 0 && barno < 6; }
    };

    static const pci_mapping MAP_NONE;

    std::vector<pci_mapping> m_map_mmio;
    std::vector<pci_mapping> m_map_io;
    pcie::details::tlm_dmi_cache m_dma_dmi_cache;

    struct target_state {
        sc_core::sc_mutex mutex;
        pcie::details::tlm_exmon exclusive;
    };
    std::array<std::unique_ptr<target_state>, 3> m_targets;
    std::unordered_map<sc_core::sc_object*, sc_core::sc_time> m_local_times;
    sc_core::sc_time& local_time();
    bool needs_sync();
    void sync();
    void b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay, unsigned int as);
    unsigned int transport_dbg(tlm::tlm_generic_payload& tx, unsigned int as);
    bool target_get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as);

    void cfg_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay);
    unsigned int cfg_transport_dbg(tlm::tlm_generic_payload& tx);
    bool cfg_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);

    void mmio_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay);
    unsigned int mmio_transport_dbg(tlm::tlm_generic_payload& tx);
    bool mmio_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);

    void io_b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay);
    unsigned int io_transport_dbg(tlm::tlm_generic_payload& tx);
    bool io_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);

    void invalidate_dma_dmi(sc_dt::uint64 start, sc_dt::uint64 end);
    bool dma_transport(const ::pci::pci_initiator_socket& socket, tlm::tlm_command command, std::uint64_t addr, std::uint64_t size,
                       void* data);

    bool has_device(std::size_t devno) const { return devno < pci_out.size() && pci_out[devno].is_bound() && !pci_out[devno].is_stubbed(); }

    const pci_mapping& lookup(const pcie::details::range& addr, bool io) const;
    const pci_mapping& rev_lookup(std::uint32_t devno, int barno) const;

public:
    //! Select ECAM configuration addressing when true, or legacy CAM when false.
    cci::cci_param<bool> pcie;
    cci::cci_param<bool> allow_dmi;
    void reset() override;

    /** Application sends messages here using pci_message_extension and GP bytes.
     * Native blocking transport only; no debug, DMI, or B/NB conversion. */
    tlm_utils::simple_target_socket_optional<host, scc::LT> message_in{"message_in"};
    /** Received messages leave through this optional standard TLM socket. */
    tlm_utils::simple_initiator_socket_optional<host, scc::LT> message_out{"message_out"};
    void send_message(::pci::pci_message&, sc_core::sc_time&);

    //! DMA and message-signaled interrupt accesses to the system address space.
    tlm_utils::simple_initiator_socket<host, scc::LT> dma_out;
    //! CPU configuration accesses, addressed relative to the configuration aperture.
    tlm_utils::simple_target_socket<host, scc::LT> cfg_in;
    //! CPU memory accesses to mapped memory BARs.
    sc_core::sc_vector<tlm_utils::simple_target_socket<host, scc::LT>> mmio_in;
    //! CPU accesses to mapped I/O BARs.
    sc_core::sc_vector<tlm_utils::simple_target_socket<host, scc::LT>> io_in;

    //! 256 function sockets, indexed by (device number << 3) | function number.
    ::pci::pci_initiator_array pci_out;

    //! Swizzled INTA output; true asserts the interrupt.
    ::tlm::scc::tlm_signal_bool_out irq_a;
    //! Swizzled INTB output; true asserts the interrupt.
    ::tlm::scc::tlm_signal_bool_out irq_b;
    //! Swizzled INTC output; true asserts the interrupt.
    ::tlm::scc::tlm_signal_bool_out irq_c;
    //! Swizzled INTD output; true asserts the interrupt.
    ::tlm::scc::tlm_signal_bool_out irq_d;

    /**
     * @brief Construct a host and initialize its socket vectors.
     * @param nm SystemC module name.
     * @param express Default value of the pcie CCI parameter.
     * @param mmio_ports Number of memory target sockets to create.
     * @param io_ports Number of I/O target sockets to create.
     */
    host(const sc_core::sc_module_name& nm, bool express = true, std::size_t mmio_ports = 1, std::size_t io_ports = 1);
    virtual ~host();
    virtual const char* kind() const override;

protected:
    void message_b_transport(tlm::tlm_generic_payload&, sc_core::sc_time&);
    tlm::tlm_sync_enum message_nb_transport(tlm::tlm_generic_payload&, tlm::tlm_phase&, sc_core::sc_time&);
    unsigned message_debug(tlm::tlm_generic_payload&);
    bool message_dmi(tlm::tlm_generic_payload&, tlm::tlm_dmi&);
    void pci_receive_message(const ::pci::pci_initiator_socket&, ::pci::pci_message&, sc_core::sc_time&) override;

    //! Return the device/function index of a socket owned by this host.
    std::uint32_t pci_devno(const ::pci::pci_initiator_socket& socket) const {
        for(std::size_t i = 0; i < pci_out.size(); ++i)
            if(&pci_out[i] == &socket)
                return static_cast<std::uint32_t>(i);
        SCC_PCIE_ERROR("PCI socket does not belong to this host");
    }

    //! Translate a TLM access in the selected PCI address space; return bytes transferred.
    virtual unsigned int transport(tlm::tlm_generic_payload& tx, const pcie::details::tlm_sbi& sideband, unsigned int as);

    //! Decode a CAM/ECAM access and forward it to the selected function on bus zero.
    virtual void pci_transport_cfg(::pci::pci_payload& tx);
    //! Forward a memory or I/O access using the current BAR mappings.
    virtual void pci_transport(::pci::pci_payload& tx, bool io);

    //! Replace a device BAR mapping, invalidating DMI for its previous mapping.
    virtual void pci_bar_map(const ::pci::pci_initiator_socket& socket, const ::pci::pci_bar& bar) override;
    //! Remove a device BAR mapping and invalidate its cached DMI grants.
    virtual void pci_bar_unmap(const ::pci::pci_initiator_socket& socket, int barno) override;
    //! Return a direct system-memory pointer for the requested access, or nullptr.
    virtual void* pci_dma_ptr(const ::pci::pci_initiator_socket& socket, ::pci::pci_access rw, std::uint64_t addr,
                              std::uint64_t size) override;
    //! Read system memory for a device; blocking DMA requires an SC_THREAD context.
    virtual bool pci_dma_read(const ::pci::pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size, void* data) override;
    //! Write system memory for a device; blocking DMA requires an SC_THREAD context.
    virtual bool pci_dma_write(const ::pci::pci_initiator_socket& socket, std::uint64_t addr, std::uint64_t size,
                               const void* data) override;
    //! Forward a device legacy interrupt after applying PCI pin swizzling.
    virtual void pci_interrupt(const ::pci::pci_initiator_socket& socket, ::pci::pci_irq irq, bool state) override;
    //! Translate a BAR-relative invalidation into the CPU-visible address space.
    virtual void pci_dmi_invalidate(const ::pci::pci_initiator_socket& socket, int bar, std::uint64_t start, std::uint64_t end) override;

    //! Obtain device DMI for a mapped BAR and translate it to PCI bus addresses.
    virtual bool get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as);

    //! Invalidate a BAR-relative range in the CPU-visible mapping.
    void invalidate_dmi_mapping(const pci_mapping& m, std::uint64_t start, std::uint64_t end);
};

} // namespace pci
} // namespace scc

#endif
