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

#ifndef SCC_PCIE_DETAILS_REGISTER_H
#define SCC_PCIE_DETAILS_REGISTER_H

#include "scc/pcie/details/range.h"
#include "scc/pcie/details/types.h"
#include <optional>
#include <scc/report.h>
#include <scc/utilities.h>
#include <systemc>
#include <tlm>
#include <variant>

#include "scc/pcie/details/tlm_dmi_cache.h"
#include "scc/pcie/details/tlm_sbi.h"

namespace scc::pcie::details {

class component;

class reg_base : public sc_core::sc_object {
private:
    std::uint64_t m_cell_size;
    std::uint64_t m_cell_count;
    std::uint64_t m_cell_stride;
    ::pci::pci_access m_access;
    bool m_rsync;
    bool m_wsync;
    bool m_wback;
    bool m_aligned;
    bool m_secure;
    std::uint64_t m_privilege;
    std::uint64_t m_minsize;
    std::uint64_t m_maxsize;
    component* m_host;

    unsigned int do_receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info);

public:
    std::size_t tag;

    std::uint64_t get_size() const;

    std::uint64_t get_address(unsigned int as = PCIE_AS_DEFAULT) const;
    range get_range(unsigned int as = PCIE_AS_DEFAULT) const;

    std::uint64_t get_cell_size() const { return m_cell_size; }
    std::uint64_t get_cell_count() const { return m_cell_count; }
    std::uint64_t get_cell_stride() const { return m_cell_stride; }

    bool is_array() const { return m_cell_count > 1; }

    ::pci::pci_access get_access() const { return m_access; }
    void set_access(::pci::pci_access rw) { m_access = rw; }

    bool is_read_only() const;
    bool is_write_only() const;

    bool is_readable() const { return is_read_allowed(m_access); }
    bool is_writeable() const { return is_write_allowed(m_access); }

    void deny_access() { m_access = ::pci::PCI_ACCESS_NONE; }
    void allow_read_only() { m_access = ::pci::PCI_ACCESS_READ; }
    void allow_write_only() { m_access = ::pci::PCI_ACCESS_WRITE; }
    void allow_read_write() { m_access = ::pci::PCI_ACCESS_READ_WRITE; }

    bool is_aligned_accesses_only() const { return m_aligned; }
    void aligned_accesses_only(bool only = true) { m_aligned = only; }

    void sync_on_read(bool sync = true) { m_rsync = sync; }
    void sync_on_write(bool sync = true) { m_wsync = sync; }

    void sync_always() { m_rsync = m_wsync = true; }
    void sync_never() { m_rsync = m_wsync = false; }

    bool is_writeback() const { return m_wback; }
    void writeback(bool wb = true) { m_wback = wb; }
    void no_writeback() { m_wback = false; }

    bool is_natural_accesses_only() const;
    void natural_accesses_only(bool only = true);

    bool is_secure() const { return m_secure; }
    void set_secure(bool set = true) { m_secure = set; }

    std::uint64_t get_privilege() const { return m_privilege; }
    void set_privilege(std::uint64_t lvl) { m_privilege = lvl; }

    std::uint64_t get_min_access_size() const { return m_minsize; }
    std::uint64_t get_max_access_size() const { return m_maxsize; }
    void set_access_size(std::uint64_t min, std::uint64_t max);

    endianess get_endian() const;

    component* get_host() const { return m_host; }
    int current_cpu() const;

    reg_base(const std::string& nm, std::uint64_t size, std::uint64_t n, std::uint64_t stride);
    reg_base(unsigned int as, const std::string& nm, std::uint64_t addr, std::uint64_t size, std::uint64_t n, std::uint64_t stride);
    virtual ~reg_base();

    const char* kind() const override { return "scc::pcie::details::reg_base"; }

    virtual void reset() = 0;

    tlm::tlm_response_status check_access(const tlm::tlm_generic_payload& tx, const tlm_sbi& info) const;

    unsigned int receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info);

    virtual void do_read(std::size_t idx, std::uint64_t off, std::uint64_t len, void* ptr, bool dbg) = 0;
    virtual void do_write(std::size_t idx, std::uint64_t off, std::uint64_t len, const void* ptr, bool dbg) = 0;

    std::string str();
    void assign(const std::vector<std::string>& sv);
};

inline std::uint64_t reg_base::get_size() const { return m_cell_stride * (m_cell_count - 1) + m_cell_size; }

inline range reg_base::get_range(unsigned int as) const {
    std::uint64_t addr = get_address(as);
    return range(addr, addr + get_size() - 1);
}

inline bool reg_base::is_read_only() const { return m_access == ::pci::PCI_ACCESS_READ; }

inline bool reg_base::is_write_only() const { return m_access == ::pci::PCI_ACCESS_WRITE; }

inline bool reg_base::is_natural_accesses_only() const { return m_aligned && m_minsize == m_cell_size && m_maxsize == m_cell_size; }

inline void reg_base::natural_accesses_only(bool only) {
    m_aligned = only;
    m_minsize = only ? m_cell_size : 0;
    m_maxsize = only ? m_cell_size : -1;
}

class reg_bank : public sc_core::sc_object {
public:
    typedef std::map<std::uint64_t, reg_base*> map_type;
    typedef std::unordered_map<const reg_base*, std::uint64_t> revmap_type;
    typedef map_type::iterator iterator;
    typedef map_type::const_iterator const_iterator;

    reg_bank(const char* name);
    virtual ~reg_bank();

    std::size_t size() const { return m_regs.size(); }

    iterator begin() { return m_regs.begin(); }
    iterator end() { return m_regs.end(); }

    const_iterator begin() const { return m_regs.begin(); }
    const_iterator end() const { return m_regs.end(); }

    bool contains(const reg_base& reg) const;
    bool contains(const std::string& reg_name) const;

    std::optional<std::uint64_t> offset_of(const reg_base& reg) const;
    std::optional<std::uint64_t> offset_of(const std::string& reg_name) const;

    void aligned_accesses_only(bool set = true);
    void natural_accesses_only(bool set = true);
    void set_access_size(std::uint64_t min, std::uint64_t max);

    void collect(std::vector<reg_base*>& regs);

    void reset();

    void insert(reg_base* reg, std::uint64_t offset);
    void remove(reg_base* reg);

    virtual unsigned int receive(tlm::tlm_generic_payload& tx, const tlm_sbi& sbi);

private:
    std::optional<bool> m_aligned_only;
    std::optional<bool> m_natural_only;
    std::optional<std::pair<std::uint64_t, std::uint64_t>> m_access_size;

    map_type m_regs;
    revmap_type m_offsets;
    std::uint64_t m_max_size;

    bool check_access(const reg_base& reg, std::uint64_t off, tlm::tlm_generic_payload& tx, const tlm_sbi& sbi) const;

    bool overlaps(const reg_base& reg, std::uint64_t off, const range& r) const;
    bool overlaps(const reg_base& reg, std::uint64_t off, std::uint64_t addr, std::uint64_t lenth) const;
    bool overlaps(const reg_base& reg0, std::uint64_t off0, const reg_base& reg1, std::uint64_t off1) const;
};

inline bool reg_bank::overlaps(const reg_base& reg, std::uint64_t off, std::uint64_t addr, std::uint64_t length) const {
    return overlaps(reg, off, range(addr, addr + length - 1));
}

template <typename DATA, std::size_t N = 1, std::size_t STRIDE = sizeof(DATA)> class reg : public reg_base {
public:
    typedef std::function<DATA(void)> readfn;
    typedef std::function<DATA(std::size_t)> readfn_tagged;
    typedef std::function<DATA(std::size_t, bool)> readfn_tagged_dbg;
    typedef std::function<void(DATA)> writefn;
    typedef std::function<void(DATA, std::size_t)> writefn_tagged;
    typedef std::function<void(DATA, std::size_t, bool)> writefn_tagged_dbg;

    bool has_readfn() const;
    bool has_writefn() const;

    void on_read(readfn rd) { m_readfn = std::move(rd); }
    void on_read(readfn_tagged rd) { m_readfn = std::move(rd); }
    void on_read(readfn_tagged_dbg rd) { m_readfn = std::move(rd); }

    template <typename HOST> void on_read(DATA (HOST::*rd)(void), HOST* host = nullptr);
    template <typename HOST> void on_read(DATA (HOST::*rd)(std::size_t), HOST* host = nullptr);
    template <typename HOST> void on_read(DATA (HOST::*rd)(bool), HOST* host = nullptr);
    template <typename HOST> void on_read(DATA (HOST::*rd)(std::size_t, bool), HOST* host = nullptr);

    void on_write(writefn wr) { m_writefn = std::move(wr); }
    void on_write(writefn_tagged wr) { m_writefn = std::move(wr); }
    void on_write(writefn_tagged_dbg wr) { m_writefn = std::move(wr); }

    template <typename HOST> void on_write(void (HOST::*wr)(DATA), HOST* host = nullptr);
    template <typename HOST> void on_write(void (HOST::*wr)(DATA, bool), HOST* host = nullptr);
    template <typename HOST> void on_write(void (HOST::*wr)(DATA, std::size_t), HOST* h = nullptr);
    template <typename HOST> void on_write(void (HOST::*wr)(DATA, std::size_t, bool), HOST* h = nullptr);

    void on_write_mask(DATA mask);
    void on_write_mask(const std::array<DATA, N>& mask);

    void read_zero();
    void ignore_write();

    void allow_read_ignore_write();

    bool is_banked() const { return m_banked; }
    void set_banked(bool set = true) { m_banked = set; }

    const DATA& bank(int bank) const;
    DATA& bank(int bank);

    const DATA& bank(int bank, std::size_t idx) const;
    DATA& bank(int bank, std::size_t idx);

    const DATA& current_bank(std::size_t idx = 0) const;
    DATA& current_bank(std::size_t idx = 0);

    const char* name() const { return sc_core::sc_object::name(); }

    reg(const std::string& name, std::initializer_list<DATA> init = {});
    reg(const std::string& name, std::uint64_t addr, DATA init = DATA());
    reg(const std::string& name, std::uint64_t addr, std::initializer_list<DATA> init);
    reg(unsigned int as, const std::string& name, std::uint64_t addr, DATA init = DATA());
    reg(unsigned int as, const std::string& name, std::uint64_t addr, std::initializer_list<DATA> init);
    virtual ~reg();
    reg() = delete;

    const char* kind() const override { return "scc::pcie::details::reg"; }

    virtual void reset() override;

    virtual void do_read(std::size_t idx, std::uint64_t off, std::uint64_t len, void* ptr, bool dbg) override;
    virtual void do_write(std::size_t idx, std::uint64_t off, std::uint64_t len, const void* ptr, bool dbg) override;

    operator DATA() const;
    operator DATA&();

    const DATA& operator[](std::size_t idx) const;
    DATA& operator[](std::size_t idx);

    DATA operator++(int);
    DATA operator--(int);

    reg<DATA, N, STRIDE>& operator++();
    reg<DATA, N, STRIDE>& operator--();

    reg<DATA, N, STRIDE>& operator=(const reg<DATA, N, STRIDE>& other);
    template <typename T> reg<DATA, N, STRIDE>& operator=(const reg<T, N>& r);

    template <typename T> reg<DATA, N, STRIDE>& operator=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator|=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator&=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator^=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator+=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator-=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator*=(const T& value);
    template <typename T> reg<DATA, N, STRIDE>& operator/=(const T& value);

    template <typename T> bool operator==(const T& other) const;
    template <typename T> bool operator!=(const T& other) const;
    template <typename T> bool operator<=(const T& other) const;
    template <typename T> bool operator>=(const T& other) const;
    template <typename T> bool operator<(const T& other) const;
    template <typename T> bool operator>(const T& other) const;

    template <typename F> DATA get_field() const;
    template <typename F> void set_field();
    template <typename F> void set_field(DATA val);

    template <const DATA BIT> void set_bit(bool set);

    virtual std::string str();
    virtual void assign(const std::vector<std::string>& s);

private:
    using config_type = std::conditional_t<N == 1, DATA, std::vector<DATA>>;
    static config_type config_value(DATA value) {
        if constexpr(N == 1)
            return value;
        else
            return std::vector<DATA>(N, value);
    }
    static config_type config_value(std::initializer_list<DATA> values) {
        SCC_PCIE_ERROR_ON(values.size() != 0 && values.size() != N, "incorrect number of register initializers");
        if constexpr(N == 1)
            return values.size() ? *values.begin() : DATA();
        else
            return values.size() ? std::vector<DATA>(values) : std::vector<DATA>(N);
    }
    void initialize_storage() {
        const auto& value = m_reset_value.get_value();
        if constexpr(N > 1)
            SCC_PCIE_ERROR_ON(value.size() != N, "incorrect number of register reset values");
        for(std::size_t i = 0; i < N; ++i) {
            if constexpr(N == 1)
                m_values[i] = m_init[i] = value;
            else
                m_values[i] = m_init[i] = value[i];
        }
        // Register reset values are configuration, captured at construction.
        m_reset_value.lock();
    }
    cci::cci_param<config_type> m_reset_value;
    DATA m_values[N]{};
    bool m_banked;
    DATA m_init[N];
    std::map<int, DATA*> m_banks;

    std::variant<std::monostate, readfn, readfn_tagged, readfn_tagged_dbg> m_readfn;
    std::variant<std::monostate, writefn, writefn_tagged, writefn_tagged_dbg> m_writefn;

    void init_bank(int bank);
};

template <typename DATA, std::size_t N, std::size_t STRIDE> bool reg<DATA, N, STRIDE>::has_readfn() const {
    return !std::holds_alternative<std::monostate>(m_readfn);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> bool reg<DATA, N, STRIDE>::has_writefn() const {
    return !std::holds_alternative<std::monostate>(m_writefn);
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_read(DATA (HOST::*rd)(void), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "read callback has no host");
    readfn fn = std::bind(rd, host);
    on_read(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_read(DATA (HOST::*rd)(bool), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "read callback has no host");
    on_read([=](std::size_t tag, bool dbg) { return (host->*rd)(dbg); });
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_read(DATA (HOST::*rd)(std::size_t), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "tagged read callback has no host");
    readfn_tagged fn = std::bind(rd, host, std::placeholders::_1);
    on_read(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_read(DATA (HOST::*rd)(std::size_t, bool), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "tagged read callback has no host");
    readfn_tagged_dbg fn = std::bind(rd, host, std::placeholders::_1, std::placeholders::_2);
    on_read(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_write(void (HOST::*wr)(DATA), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "write callback has no host");
    writefn fn = std::bind(wr, host, std::placeholders::_1);
    on_write(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_write(void (HOST::*wr)(DATA, bool), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "write callback has no host");
    on_write([=](DATA val, std::size_t tag, bool debug) { (host->*wr)(val, debug); });
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_write(void (HOST::*wr)(DATA, std::size_t), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "tagged write callback has no host");
    writefn_tagged fn = std::bind(wr, host, std::placeholders::_1, std::placeholders::_2);
    on_write(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename HOST>
void reg<DATA, N, STRIDE>::on_write(void (HOST::*wr)(DATA, std::size_t, bool), HOST* host) {
    if(host == nullptr)
        host = dynamic_cast<HOST*>(get_host());
    if(host == nullptr)
        host = scc::get_parent<HOST>(*this);
    SCC_PCIE_ERROR_ON(!host, "tagged write callback has no host");
    writefn_tagged_dbg fn = std::bind(wr, host, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
    on_write(std::move(fn));
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::on_write_mask(DATA mask) {
    on_write([this, mask](DATA val, std::size_t i) -> void {
        std::size_t idx = N > 1 ? i : 0;
        current_bank(idx) = (current_bank(idx) & ~mask) | (val & mask);
    });
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::on_write_mask(const std::array<DATA, N>& mask) {
    on_write([this, mask](DATA val, std::size_t i) -> void {
        std::size_t idx = N > 1 ? i : 0;
        current_bank(idx) = (current_bank(idx) & ~mask[idx]) | (val & mask[idx]);
    });
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::read_zero() {
    on_read([]() -> DATA { return 0; });
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::ignore_write() {
    on_write([&](DATA val) -> void {
        (void)val;
        SCCDEBUG(name()) << fmt::sprintf("write to read-only register %s", sc_core::sc_object::basename());
    });
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::allow_read_ignore_write() {
    allow_read_write();
    ignore_write();
}

template <typename DATA, std::size_t N, std::size_t STRIDE> const DATA& reg<DATA, N, STRIDE>::bank(int bk) const { return bank(bk, 0); }

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA& reg<DATA, N, STRIDE>::bank(int bk) { return bank(bk, 0); }

template <typename DATA, std::size_t N, std::size_t STRIDE> const DATA& reg<DATA, N, STRIDE>::bank(int bk, std::size_t idx) const {
    SCC_PCIE_ERROR_ON(idx >= N, "index %zu out of bounds", idx);
    if(bk == 0 || !m_banked)
        return m_values[idx];
    if(m_banks.find(bk) == m_banks.end())
        return m_init[idx];
    return m_banks.at(bk)[idx];
}

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA& reg<DATA, N, STRIDE>::bank(int bk, std::size_t idx) {
    SCC_PCIE_ERROR_ON(idx >= N, "index %zu out of bounds", idx);
    if(bk == 0 || !m_banked)
        return m_values[idx];
    if(m_banks.find(bk) == m_banks.end())
        init_bank(bk);
    return m_banks[bk][idx];
}

template <typename DATA, std::size_t N, std::size_t STRIDE> const DATA& reg<DATA, N, STRIDE>::current_bank(std::size_t idx) const {
    return bank(m_banked ? current_cpu() : SBI_CPUID_DEFAULT, idx);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA& reg<DATA, N, STRIDE>::current_bank(std::size_t idx) {
    return bank(m_banked ? current_cpu() : SBI_CPUID_DEFAULT, idx);
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
reg<DATA, N, STRIDE>::reg(const std::string& nm, std::initializer_list<DATA> init)
: reg_base(nm, sizeof(DATA), N, STRIDE)
, m_reset_value(std::string(sc_core::sc_object::name()) + ".reset_value", config_value(init), "Register reset value",
                cci::CCI_ABSOLUTE_NAME)
, m_banked(false)
, m_init()
, m_banks()
, m_readfn()
, m_writefn() {
    initialize_storage();
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
reg<DATA, N, STRIDE>::reg(const std::string& nm, std::uint64_t addr, DATA def)
: reg(PCIE_AS_DEFAULT, nm, addr, def) {}

template <typename DATA, std::size_t N, std::size_t STRIDE>
reg<DATA, N, STRIDE>::reg(const std::string& nm, std::uint64_t addr, std::initializer_list<DATA> init)
: reg(PCIE_AS_DEFAULT, nm, addr, init) {}

template <typename DATA, std::size_t N, std::size_t STRIDE>
reg<DATA, N, STRIDE>::reg(unsigned int a, const std::string& nm, std::uint64_t addr, DATA d)
: reg_base(a, nm, addr, sizeof(DATA), N, STRIDE)
, m_reset_value(std::string(sc_core::sc_object::name()) + ".reset_value", config_value(d), "Register reset value", cci::CCI_ABSOLUTE_NAME)
, m_banked(false)
, m_init()
, m_banks()
, m_readfn()
, m_writefn() {
    initialize_storage();
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
reg<DATA, N, STRIDE>::reg(unsigned int a, const std::string& nm, std::uint64_t addr, std::initializer_list<DATA> init)
: reg_base(a, nm, addr, sizeof(DATA), N, STRIDE)
, m_reset_value(std::string(sc_core::sc_object::name()) + ".reset_value", config_value(init), "Register reset value",
                cci::CCI_ABSOLUTE_NAME)
, m_banked(false)
, m_init()
, m_banks()
, m_readfn()
, m_writefn() {
    initialize_storage();
}

template <typename DATA, std::size_t N, std::size_t STRIDE> reg<DATA, N, STRIDE>::~reg() {
    for(auto bank : m_banks)
        delete[] bank.second;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::reset() {
    for(std::size_t i = 0; i < N; i++)
        m_values[i] = m_init[i];

    for(auto bank : m_banks) {
        for(unsigned int i = 0; i < N; i++)
            m_banks[bank.first][i] = m_init[i];
    }
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
void reg<DATA, N, STRIDE>::do_read(std::size_t idx, std::uint64_t off, std::uint64_t len, void* ptr, bool dbg) {
    SCC_PCIE_ERROR_ON(idx >= N, "register index out of bounds");
    SCC_PCIE_ERROR_ON(off + len > get_cell_size(), "invalid access length");

    DATA val;
    std::size_t iot = N > 1 ? idx : tag;

    if(std::holds_alternative<readfn_tagged_dbg>(m_readfn))
        val = std::get<readfn_tagged_dbg>(m_readfn)(iot, dbg);
    else if(std::holds_alternative<readfn_tagged>(m_readfn))
        val = std::get<readfn_tagged>(m_readfn)(iot);
    else if(std::holds_alternative<readfn>(m_readfn))
        val = std::get<readfn>(m_readfn)();
    else
        val = current_bank(idx);

    if(!dbg && is_writeback())
        current_bank(idx) = val;

    if(get_endian() != host_endian())
        val = bswap(val);

    memcpy(ptr, (std::uint8_t*)&val + off, len);
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
void reg<DATA, N, STRIDE>::do_write(std::size_t idx, std::uint64_t off, std::uint64_t len, const void* ptr, bool dbg) {
    SCC_PCIE_ERROR_ON(idx >= N, "register index out of bounds");
    SCC_PCIE_ERROR_ON(off + len > get_cell_size(), "invalid access length");
    std::size_t iot = N > 1 ? idx : tag;

    DATA val = current_bank(idx);
    if(get_endian() != host_endian())
        val = bswap(val);

    memcpy((std::uint8_t*)&val + off, ptr, len);

    if(get_endian() != host_endian())
        val = bswap(val);

    if(std::holds_alternative<writefn_tagged_dbg>(m_writefn))
        std::get<writefn_tagged_dbg>(m_writefn)(val, iot, dbg);
    else if(std::holds_alternative<writefn_tagged>(m_writefn))
        std::get<writefn_tagged>(m_writefn)(val, iot);
    else if(std::holds_alternative<writefn>(m_writefn))
        std::get<writefn>(m_writefn)(val);
    else
        current_bank(idx) = val;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> reg<DATA, N, STRIDE>::operator DATA() const { return current_bank(); }

template <typename DATA, std::size_t N, std::size_t STRIDE> reg<DATA, N, STRIDE>::operator DATA&() { return current_bank(); }

template <typename DATA, std::size_t N, std::size_t STRIDE> const DATA& reg<DATA, N, STRIDE>::operator[](std::size_t idx) const {
    return current_bank(idx);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA& reg<DATA, N, STRIDE>::operator[](std::size_t idx) {
    return current_bank(idx);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA reg<DATA, N, STRIDE>::operator++(int unused) {
    (void)unused;
    DATA result = current_bank();

    for(std::size_t i = 0; i < N; i++)
        ++current_bank(i);

    return result;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> DATA reg<DATA, N, STRIDE>::operator--(int unused) {
    (void)unused;
    DATA result = current_bank();

    for(std::size_t i = 0; i < N; i++)
        --current_bank(i);

    return result;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator++() {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i)++;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator--() {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i)--;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
inline reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator=(const reg<DATA, N, STRIDE>& r) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) = r.current_bank(i);
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator=(const reg<T, N>& r) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) = r.current_bank(i);
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) = value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator|=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) |= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator&=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) &= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator^=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) ^= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator+=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) += value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator-=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) -= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator*=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) *= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
reg<DATA, N, STRIDE>& reg<DATA, N, STRIDE>::operator/=(const T& value) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) /= value;
    return *this;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator==(const T& other) const {
    for(std::size_t i = 0; i < N; i++)
        if(current_bank(i) != other)
            return false;
    return true;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator<(const T& other) const {
    for(std::size_t i = 0; i < N; i++)
        if(current_bank(i) >= other)
            return false;
    return true;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator>(const T& other) const {
    for(std::size_t i = 0; i < N; i++)
        if(current_bank(i) <= other)
            return false;
    return true;
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator!=(const T& other) const {
    return !operator==(other);
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator<=(const T& other) const {
    return !operator>(other);
}

template <typename DATA, std::size_t N, std::size_t STRIDE>
template <typename T>
inline bool reg<DATA, N, STRIDE>::operator>=(const T& other) const {
    return !operator<(other);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> template <typename F> inline DATA reg<DATA, N, STRIDE>::get_field() const {
    return ::bit_sub(static_cast<typename F::base>(current_bank()), F::OFFSET, F::LENGTH);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> template <typename F> inline void reg<DATA, N, STRIDE>::set_field() {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) |= bitmask(F::LENGTH, F::OFFSET);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> template <typename F> inline void reg<DATA, N, STRIDE>::set_field(DATA val) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) = (current_bank(i) & ~bitmask(F::LENGTH, F::OFFSET)) |
                          ((static_cast<std::uint64_t>(val) << F::OFFSET) & bitmask(F::LENGTH, F::OFFSET));
}

template <typename DATA, std::size_t N, std::size_t STRIDE> template <const DATA BIT> inline void reg<DATA, N, STRIDE>::set_bit(bool set) {
    for(std::size_t i = 0; i < N; i++)
        current_bank(i) = set ? current_bank(i) | BIT : current_bank(i) & ~BIT;
}

template <typename DATA, std::size_t N, std::size_t STRIDE> std::string reg<DATA, N, STRIDE>::str() { return reg_base::str(); }

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::assign(const std::vector<std::string>& sv) {
    reg_base::assign(sv);
}

template <typename DATA, std::size_t N, std::size_t STRIDE> void reg<DATA, N, STRIDE>::init_bank(int bank) {
    SCC_PCIE_ERROR_ON(!m_banked, "cannot create banks in register %s", name());

    if(bank == 0 || m_banks.find(bank) != m_banks.end())
        return;

    m_banks[bank] = new DATA[N];
    for(std::size_t i = 0; i < N; i++)
        m_banks[bank][i] = m_init[i];
}

} // namespace scc::pcie::details

#endif
