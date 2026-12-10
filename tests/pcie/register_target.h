// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

#ifndef SCC_TEST_PCIE_REGISTER_TARGET_H
#define SCC_TEST_PCIE_REGISTER_TARGET_H

#include <scc/pcie/details/component.h>
#include <scc/pcie/details/register_map.h>
#include <scc/pcie/details/tlm_dmi_cache.h>
#include <scc/pcie/details/tlm_sbi.h>
#include <tlm_utils/simple_target_socket.h>
#include <unordered_map>

namespace pcie_test_support {

/** Generic register/DMI target used by the PCIe regression, not by the PCI
 * host or endpoint models. */
class register_target : public scc::pcie::details::component, public scc::resetable {
    struct context {
        sc_core::sc_time delay;
        const scc::pcie::details::tlm_sbi* info = nullptr;
    };
    std::unordered_map<sc_core::sc_object*, context> m_contexts;
    std::unordered_map<unsigned int, scc::pcie::details::register_map> m_registers;
    scc::pcie::details::tlm_dmi_cache m_dmi;
    sc_core::sc_mutex m_mutex;
    context& current();
    unsigned int dispatch(tlm::tlm_generic_payload& tx, bool debug);
    void b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay);
    unsigned int transport_dbg(tlm::tlm_generic_payload& tx);
    bool get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);

protected:
    void handle_clock_update(const sc_core::sc_time&, const sc_core::sc_time&) override;
    bool in_debug_transaction() { return current().info && current().info->is_debug; }

public:
    tlm_utils::simple_target_socket<register_target, scc::LT> in;
    cci::cci_param<scc::pcie::details::endianess> endian;
    cci::cci_param<unsigned int> read_latency;
    cci::cci_param<unsigned int> write_latency;
    explicit register_target(const sc_core::sc_module_name& name);
    void set_little_endian() { endian = scc::pcie::details::ENDIAN_LITTLE; }
    void set_big_endian() { endian = scc::pcie::details::ENDIAN_BIG; }
    int current_cpu() { return current().info ? current().info->cpuid : 0; }

    template <typename T>
    void add_register(scc::sc_register_w_storage<T>& reg, std::uint64_t offset, unsigned int as = scc::pcie::details::PCIE_AS_DEFAULT,
                      ::pci::pci_access access = ::pci::PCI_ACCESS_READ_WRITE) {
        m_registers[as].add(reg.r, offset, access);
    }
    void reset() override;
    void map_dmi(unsigned char* ptr, std::uint64_t start, std::uint64_t end, ::pci::pci_access access);
    void remap_dmi(const sc_core::sc_time& read, const sc_core::sc_time& write);
    void unmap_dmi(std::uint64_t start, std::uint64_t end);
};

} // namespace pcie_test_support
#endif
