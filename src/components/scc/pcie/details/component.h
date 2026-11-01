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

#ifndef SCC_PCIE_DETAILS_COMPONENT_H
#define SCC_PCIE_DETAILS_COMPONENT_H

#include "scc/pcie/details/range.h"
#include "scc/pcie/details/register.h"
#include "scc/pcie/details/types.h"
#include "scc/pcie/details/tlm_dmi_cache.h"
#include "scc/pcie/details/tlm_exmon.h"
#include "scc/pcie/details/tlm_sbi.h"
#include <pci/pci.h>
#include <scc/utilities.h>
#include <systemc>
#include <thread>
#include <tlm/scc/signal_target_mixin.h>
#include <tlm>
#include <tlm_utils/simple_target_socket.h>

namespace scc::pcie::details {

class component : public sc_core::sc_module {
private:
    static const std::thread::id m_kernel_thread;
    static sc_core::sc_process_b* current_process();
    struct proc_data {
        sc_core::sc_time time;
        tlm::tlm_generic_payload* tx;
        const tlm_sbi* sbi;
        unsigned int as;
        proc_data()
        : time(sc_core::SC_ZERO_TIME)
        , tx(nullptr)
        , sbi(nullptr)
        , as(PCIE_AS_DEFAULT) {}
    };

    mutable std::mutex m_process_mutex;
    std::unordered_map<sc_core::sc_process_b*, proc_data> m_processes;

    const proc_data& lookup_process_data(sc_core::sc_process_b* proc = current_process()) const;
    proc_data& lookup_process_data(sc_core::sc_process_b* proc = current_process());

    std::unordered_map<unsigned int, reg_bank*> m_registers;
    unsigned int forward_to_regs(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as);
    reg_bank& lookup_address_space(unsigned int as);
    reg_bank* find_address_space(unsigned int as) const;

    sc_core::sc_event m_clkrst_ev;
    bool m_reset_active = false;
    sc_core::sc_time m_clock_period = sc_core::SC_ZERO_TIME;
    void clock_changed();

    struct target_state {
        sc_core::sc_mutex mutex;
        tlm_dmi_cache dmi;
        tlm_exmon exmon;
        std::vector<std::function<void(std::uint64_t, std::uint64_t)>> invalidators;
    };
    std::unordered_map<unsigned int, std::unique_ptr<target_state>> m_targets;
    target_state& target_for(unsigned int as);
    unsigned int dispatch_target(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as);
    void invalidate_target_dmi(std::uint64_t start, std::uint64_t end);

    void do_reset();

public:
    sc_core::sc_time& local_time(sc_core::sc_process_b* proc = current_process());
    sc_core::sc_time local_time_stamp(sc_core::sc_process_b* proc = current_process());

    bool needs_sync(sc_core::sc_process_b* proc = current_process());
    void sync(sc_core::sc_process_b* proc = current_process());

    virtual void invalidate_dmi(std::uint64_t start, std::uint64_t end);

    virtual void update_local_time(sc_core::sc_time& local_time, sc_core::sc_process_b* proc);

    cci::cci_param<bool> allow_dmi;

    sc_core::sc_object* find_child(const std::string& name) const {
        return sc_core::sc_find_object((std::string(this->name()) + "." + name).c_str());
    }
    virtual void session_suspend() {}
    virtual void session_resume() {}
    bool is_local_process(sc_core::sc_process_b* proc = current_process()) const {
        for(auto* parent = proc ? proc->get_parent_object() : nullptr; parent; parent = parent->get_parent_object())
            if(parent == this)
                return true;
        return false;
    }

    cci::cci_param<endianess> endian;

    cci::cci_param<unsigned int> read_latency;
    cci::cci_param<unsigned int> write_latency;

    sc_core::sc_time read_cycles() const { return clock_cycles(read_latency); }
    sc_core::sc_time write_cycles() const { return clock_cycles(write_latency); }

    void set_little_endian() { endian = ENDIAN_LITTLE; }
    void set_big_endian() { endian = ENDIAN_BIG; }

    bool is_little_endian() const;
    bool is_big_endian() const;
    bool is_host_endian() const;

    template <typename T> T to_host_endian(T val) const;
    template <typename T> T from_host_endian(T val) const;

    int current_cpu() const { return current_sideband().cpuid; }

    void aligned_accesses_only(bool only = true);
    void aligned_accesses_only(unsigned int as, bool only = true);

    void natural_accesses_only(bool only = true);
    void natural_accesses_only(unsigned int as, bool only = true);

    void set_access_size(std::uint64_t min, std::uint64_t max);
    void set_access_size(unsigned int as, std::uint64_t min, std::uint64_t max);

    void add_register(reg_base* reg, std::uint64_t offset, unsigned int as);
    void remove_register(reg_base* reg);

    std::vector<reg_base*> get_registers() const;
    std::vector<reg_base*> get_registers(unsigned int as) const;

    unsigned int address_space_of(const reg_base& reg) const;
    unsigned int address_space_of(const std::string& reg_name) const;

    std::uint64_t offset_of(const reg_base& reg, unsigned int as) const;
    std::uint64_t offset_of(const reg_base& reg) const;
    std::uint64_t offset_of(const std::string& reg_name, unsigned int as) const;
    std::uint64_t offset_of(const std::string& reg_name) const;

    void unmap_dmi(std::uint64_t start, std::uint64_t end);
    void remap_dmi(const sc_core::sc_time& rdlat, const sc_core::sc_time& wrlat);

    void map_dmi(const tlm::tlm_dmi& dmi, unsigned int as = PCIE_AS_DEFAULT);
    void map_dmi(unsigned char* ptr, std::uint64_t start, std::uint64_t end, ::pci::pci_access a, unsigned int = PCIE_AS_DEFAULT);

    virtual unsigned int receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info, unsigned int as);

    virtual tlm::tlm_response_status read(const range& addr, void* data, const tlm_sbi& info, unsigned int);
    virtual tlm::tlm_response_status read(const range& addr, void* data, const tlm_sbi& info);

    virtual tlm::tlm_response_status write(const range& addr, const void* data, const tlm_sbi& info, unsigned int);
    virtual tlm::tlm_response_status write(const range& addr, const void* data, const tlm_sbi& info);

    sc_core::sc_in<sc_core::sc_time> clk;
    ::tlm::scc::tlm_signal_bool_in rst;

    SC_HAS_PROCESS(component);

    component() = delete;
    component(const component&) = delete;
    component(const sc_core::sc_module_name& nm);
    component(const sc_core::sc_module_name& nm, bool dmi, unsigned int bus_width);
    virtual ~component();
    const char* kind() const override { return "scc::pcie::details::component"; }

    virtual void reset();

    virtual void wait_clock_reset();
    virtual void wait_clock_cycle();
    virtual void wait_clock_cycles(std::uint64_t num);

    sc_core::sc_time clock_cycle() const { return clk.read(); }
    sc_core::sc_time clock_cycles(std::size_t n) const { return clock_cycle() * n; }

    std::uint64_t clock_hz() const {
        const auto period = clock_cycle();
        return period == sc_core::SC_ZERO_TIME ? 0 : static_cast<std::uint64_t>(1.0 / period.to_seconds() + 0.5);
    }

    virtual unsigned int transport(tlm::tlm_generic_payload& tx, const tlm_sbi& sideband, unsigned int as);

    virtual void handle_clock_update(const sc_core::sc_time& oldclk, const sc_core::sc_time& newclk);
    virtual void handle_clock_update(std::uint64_t oldclk, std::uint64_t newclk);

protected:
    bool is_thread(sc_core::sc_process_b* proc = nullptr) const;
    bool in_transaction(sc_core::sc_process_b* proc = current_process()) const;
    bool in_debug_transaction(sc_core::sc_process_b* proc = current_process()) const;
    bool in_secure_transaction(sc_core::sc_process_b* proc = current_process()) const;
    int current_privilege(sc_core::sc_process_b* proc = current_process()) const;

    const tlm::tlm_generic_payload& current_transaction(sc_core::sc_process_b* proc = current_process()) const;
    const tlm_sbi& current_sideband(sc_core::sc_process_b* proc = current_process()) const;
    std::size_t current_transaction_size(sc_core::sc_process_b* proc = current_process()) const;
    range current_transaction_address(sc_core::sc_process_b* proc = current_process()) const;
    unsigned int current_transaction_address_space(sc_core::sc_process_b* proc = current_process()) const;

    void set_current_transaction(tlm::tlm_generic_payload& tx, const tlm_sbi& sbi, unsigned int as,
                                 sc_core::sc_process_b* proc = current_process());
    void clear_current_transaction(sc_core::sc_process_b* proc = current_process());
    void set_current_response_status(tlm::tlm_response_status status, sc_core::sc_process_b* proc = current_process());

    template <typename MODULE> void register_target_socket(tlm_utils::simple_target_socket<MODULE>& socket, unsigned int as) {
        target_for(as).invalidators.emplace_back([&socket](std::uint64_t start, std::uint64_t end) {
            auto& port = socket.get_base_port();
            for(int i = 0; i < port.size(); ++i)
                port.get_interface(i)->invalidate_direct_mem_ptr(start, end);
        });
    }
    void b_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay, unsigned int as);
    unsigned int transport_dbg(tlm::tlm_generic_payload& tx, unsigned int as);
    bool target_get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as);
    virtual bool get_direct_mem_ptr(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi, unsigned int as);
};

inline const component::proc_data& component::lookup_process_data(sc_core::sc_process_b* proc) const {
    std::lock_guard<std::mutex> lock(m_process_mutex);
    if(m_processes.find(proc) == m_processes.end()) {
        static proc_data none;
        return none;
    }

    return m_processes.at(proc);
}

inline component::proc_data& component::lookup_process_data(sc_core::sc_process_b* proc) {
    std::lock_guard<std::mutex> lock(m_process_mutex);
    return m_processes[proc];
}

inline bool component::in_transaction(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.tx != nullptr;
}

inline bool component::in_debug_transaction(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.sbi && current.sbi->is_debug;
}

inline bool component::in_secure_transaction(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.sbi && current.sbi->is_secure;
}

inline int component::current_privilege(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.sbi ? current.sbi->privilege : SBI_PRIVILEGE_NONE;
}

inline const tlm::tlm_generic_payload& component::current_transaction(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    SCC_PCIE_ERROR_ON(!current.tx, "no current transaction");
    return *current.tx;
}

inline const tlm_sbi& component::current_sideband(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.sbi ? *current.sbi : SBI_NONE;
}

inline std::size_t component::current_transaction_size(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.tx ? current.tx->get_data_length() : 0;
}

inline range component::current_transaction_address(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.tx ? range(*current.tx) : range(0, U64_MAX);
}

inline unsigned int component::current_transaction_address_space(sc_core::sc_process_b* proc) const {
    const auto& current = lookup_process_data(proc);
    return current.as;
}

inline void component::set_current_response_status(tlm::tlm_response_status sts, sc_core::sc_process_b* proc) {
    const auto& current = lookup_process_data(proc);
    if(current.tx)
        current.tx->set_response_status(sts);
}

inline component::component(const sc_core::sc_module_name& nm)
: component(nm, true, 64) {}

inline bool component::is_little_endian() const { return endian == ENDIAN_LITTLE; }

inline bool component::is_big_endian() const { return endian == ENDIAN_BIG; }

inline bool component::is_host_endian() const { return endian == host_endian(); }

template <typename T> inline T component::to_host_endian(T val) const { return is_host_endian() ? val : bswap(val); }

template <typename T> inline T component::from_host_endian(T val) const { return is_host_endian() ? val : bswap(val); }

inline void component::aligned_accesses_only(bool only) {
    for(auto& [_, regs] : m_registers)
        regs->aligned_accesses_only(only);
}

inline void component::aligned_accesses_only(unsigned int as, bool only) {
    if(auto* regs = find_address_space(as))
        regs->aligned_accesses_only(only);
}

inline void component::natural_accesses_only(bool only) {
    for(auto& [_, regs] : m_registers)
        regs->natural_accesses_only(only);
}

inline void component::natural_accesses_only(unsigned int as, bool only) {
    if(auto* regs = find_address_space(as))
        regs->natural_accesses_only(only);
}

inline void component::set_access_size(std::uint64_t min, std::uint64_t max) {
    for(auto [_, regs] : m_registers)
        regs->set_access_size(min, max);
}

inline void component::set_access_size(unsigned int as, std::uint64_t min, std::uint64_t max) {
    if(auto* regs = find_address_space(as))
        regs->set_access_size(min, max);
}

inline std::vector<reg_base*> component::get_registers() const { return get_registers(PCIE_AS_DEFAULT); }

} // namespace scc::pcie::details

#endif
