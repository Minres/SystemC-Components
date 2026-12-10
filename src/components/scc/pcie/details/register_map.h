// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

#ifndef SCC_PCIE_DETAILS_REGISTER_MAP_H
#define SCC_PCIE_DETAILS_REGISTER_MAP_H

#include "types.h"
#include <algorithm>
#include <functional>
#include <nonstd/flat_map.hpp>
#include <scc/register.h>

namespace scc::pcie::details {

/** Non-owning address map for native SCC registers. Storage and callbacks belong
 * to sc_register; this map supplies PCIe access permissions and byte ordering. */
class register_map {
    struct entry {
        scc::resource_access_if* resource;
        ::pci::pci_access access;
        bool sync_read;
        bool sync_write;
        std::function<bool(bool, bool, bool, std::uint8_t*, std::size_t, std::size_t, sc_core::sc_time&)> transfer;
        std::function<void()> reset;
    };
    nonstd::flat_map<std::uint64_t, entry> m_entries;

public:
    template <typename REG>
    void add(REG& reg, std::uint64_t offset, ::pci::pci_access access = ::pci::PCI_ACCESS_READ_WRITE, bool sync_read = false,
             bool sync_write = false) {
        SCC_PCIE_ERROR_ON(!reg.size() || offset > U64_MAX - (reg.size() - 1), "invalid register mapping for %s", reg.full_name());
        for(const auto& [base, other] : m_entries) {
            SCC_PCIE_ERROR_ON(other.resource == &reg, "register %s already mapped", reg.full_name());
            SCC_PCIE_ERROR_ON(offset <= base + other.resource->size() - 1 && base <= offset + reg.size() - 1, "register %s overlaps %s",
                              reg.full_name(), other.resource->full_name());
        }

        // Native storage wrappers initially contain the constructor argument;
        // apply the locked CCI preset before the first transaction or reset.
        reg.put(reg.res_val.get_value());
        m_entries.emplace(
            offset,
            entry{&reg, access, sync_read, sync_write,
                  [&reg](bool write, bool debug, bool swap, std::uint8_t* data, std::size_t off, std::size_t len, sc_core::sc_time& delay) {
                      auto value = reg.get();
                      auto* bytes = reinterpret_cast<std::uint8_t*>(&value);
                      if(!write) {
                          const bool ok = debug ? reg.read_dbg(bytes, sizeof(value), 0) : reg.read(bytes, sizeof(value), 0, delay);
                          if(!ok)
                              return false;
                      }
                      if(swap)
                          std::reverse(bytes, bytes + sizeof(value));
                      if(!write) {
                          std::copy(bytes + off, bytes + off + len, data);
                          return true;
                      }
                      std::copy(data, data + len, bytes + off);
                      if(swap)
                          std::reverse(bytes, bytes + sizeof(value));
                      return debug ? reg.write_dbg(bytes, sizeof(value), 0) : reg.write(bytes, sizeof(value), 0, delay);
                  },
                  // Hardware reset must not execute software write callbacks.
                  [&reg] { reg.put(reg.res_val.get_value()); }});
    }

    bool empty() const { return m_entries.empty(); }
    unsigned int receive(tlm::tlm_generic_payload& tx, bool debug, bool swap, sc_core::sc_time& delay, const std::function<void()>& sync);
};

} // namespace scc::pcie::details

#endif
