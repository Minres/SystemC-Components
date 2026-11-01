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

#ifndef SCC_PCIE_DETAILS_DMI_CACHE_H
#define SCC_PCIE_DETAILS_DMI_CACHE_H

#include "scc/pcie/details/range.h"
#include "scc/pcie/details/types.h"
#include <pci/pci.h>
#include <systemc>
#include <tlm>

namespace scc::pcie::details {

inline ::pci::pci_access tlm_command_to_access(tlm::tlm_command c) {
    switch(c) {
    case tlm::TLM_READ_COMMAND:
        return ::pci::PCI_ACCESS_READ;
    case tlm::TLM_WRITE_COMMAND:
        return ::pci::PCI_ACCESS_WRITE;
    case tlm::TLM_IGNORE_COMMAND:
        return ::pci::PCI_ACCESS_NONE;
    default:
        SCC_PCIE_ERROR("illegal TLM command %d", (int)c);
    }
}

inline tlm::tlm_command tlm_command_from_access(::pci::pci_access acs) {
    switch(acs) {
    case ::pci::PCI_ACCESS_NONE:
        return tlm::TLM_IGNORE_COMMAND;
    case ::pci::PCI_ACCESS_READ:
        return tlm::TLM_READ_COMMAND;
    case ::pci::PCI_ACCESS_WRITE:
        return tlm::TLM_WRITE_COMMAND;
    case ::pci::PCI_ACCESS_READ_WRITE:
        return tlm::TLM_WRITE_COMMAND;
    default:
        SCC_PCIE_ERROR("illegal access mode: %d", (int)acs);
    }
}

class tlm_dmi_cache {
private:
    mutable std::mutex m_mtx;

    std::size_t m_limit;
    std::vector<tlm::tlm_dmi> m_entries;

    void insert_locked(const tlm::tlm_dmi& dmi);

public:
    std::size_t get_entry_limit() const { return m_limit; }
    void set_entry_limit(std::size_t lim) { m_limit = lim; }

    std::vector<tlm::tlm_dmi> get_entries() { return m_entries; }
    const std::vector<tlm::tlm_dmi>& get_entries() const { return m_entries; }

    tlm_dmi_cache();
    virtual ~tlm_dmi_cache();

    void insert(const tlm::tlm_dmi& dmi);

    bool invalidate(std::uint64_t start, std::uint64_t end);
    bool invalidate(const range& r);

    bool lookup(const range& r, ::pci::pci_access rwx, tlm::tlm_dmi& dmi);
    bool lookup(const range& addr, tlm::tlm_command c, tlm::tlm_dmi& dmi);
    bool lookup(std::uint64_t addr, std::uint64_t size, tlm::tlm_command c, tlm::tlm_dmi& dmi);
    bool lookup(const tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);
};

inline bool tlm_dmi_cache::lookup(const range& addr, tlm::tlm_command command, tlm::tlm_dmi& dmi) {
    return lookup(addr, tlm_command_to_access(command), dmi);
}

inline bool tlm_dmi_cache::lookup(std::uint64_t addr, std::uint64_t size, tlm::tlm_command command, tlm::tlm_dmi& dmi) {
    return lookup({addr, addr + size - 1}, command, dmi);
}

inline bool tlm_dmi_cache::lookup(const tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) { return lookup(tx, tx.get_command(), dmi); }

inline void dmi_set_access(tlm::tlm_dmi& dmi, ::pci::pci_access a) {
    switch(a) {
    case ::pci::PCI_ACCESS_READ:
        dmi.allow_read();
        break;
    case ::pci::PCI_ACCESS_WRITE:
        dmi.allow_write();
        break;
    case ::pci::PCI_ACCESS_READ_WRITE:
        dmi.allow_read_write();
        break;
    default:
        dmi.allow_none();
    }
}

inline bool dmi_check_access(const tlm::tlm_dmi& dmi, ::pci::pci_access acs) {
    switch(acs) {
    case ::pci::PCI_ACCESS_READ:
        return dmi.is_read_allowed();
    case ::pci::PCI_ACCESS_WRITE:
        return dmi.is_write_allowed();
    case ::pci::PCI_ACCESS_READ_WRITE:
        return dmi.is_read_write_allowed();
    case ::pci::PCI_ACCESS_NONE:
        return true;
    default:
        SCC_PCIE_ERROR("illegal access mode: %d", static_cast<int>(acs));
    }
}

inline std::uint64_t dmi_get_size(const tlm::tlm_dmi& dmi) { return dmi.get_end_address() - dmi.get_start_address() + 1; }

inline unsigned char* dmi_get_ptr(const tlm::tlm_dmi& dmi, std::uint64_t addr) {
    return dmi.get_dmi_ptr() + addr - dmi.get_start_address();
}

inline void dmi_set_start_address(tlm::tlm_dmi& dmi, std::uint64_t addr) {
    dmi.set_dmi_ptr(dmi_get_ptr(dmi, addr));
    dmi.set_start_address(addr);
}

} // namespace scc::pcie::details

#endif
