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

#include "scc/pcie/details/register.h"
#include "scc/pcie/details/component.h"
#include <scc/report.h>

namespace scc::pcie::details {

std::uint64_t reg_base::get_address(unsigned int as) const { return m_host ? m_host->offset_of(*this, as) : 0; }

void reg_base::set_access_size(std::uint64_t min, std::uint64_t max) {
    SCC_PCIE_ERROR_ON(min > max, "invalid access size specification");
    SCC_PCIE_ERROR_ON(max > m_cell_size, "maximum access size exceeded");
    m_minsize = min;
    m_maxsize = max;
}

endianess reg_base::get_endian() const { return m_host ? m_host->endian : host_endian(); }

int reg_base::current_cpu() const { return m_host ? m_host->current_cpu() : SBI_CPUID_DEFAULT; }

reg_base::reg_base(const std::string& regname, std::uint64_t cell_size, std::uint64_t cell_count, std::uint64_t cell_stride)
: sc_core::sc_object(regname.c_str())
, m_cell_size(cell_size)
, m_cell_count(cell_count)
, m_cell_stride(cell_stride)
, m_access(::pci::PCI_ACCESS_READ_WRITE)
, m_rsync(false)
, m_wsync(false)
, m_wback(true)
, m_aligned(false)
, m_secure(false)
, m_privilege(0)
, m_minsize(0)
, m_maxsize(U64_MAX)
, m_host(scc::get_parent<component>(*this))
, tag() {
    SCC_PCIE_ERROR_ON(m_cell_size == 0, "register cell size cannot be 0");
    SCC_PCIE_ERROR_ON(m_cell_count == 0, "register cell count cannot be 0");
    SCC_PCIE_ERROR_ON(m_cell_stride < m_cell_size, "cell stride less than size");
}

reg_base::reg_base(unsigned int space, const std::string& regname, std::uint64_t addr, std::uint64_t cell_size, std::uint64_t cell_count,
                   std::uint64_t cell_stride)
: reg_base(regname, cell_size, cell_count, cell_stride) {
    SCC_PCIE_ERROR_ON(!m_host, "register '%s' outside component", name());
    m_host->add_register(this, addr, space);
}

reg_base::~reg_base() {
    if(m_host)
        m_host->remove_register(this);
}

unsigned int reg_base::do_receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info) {
    unsigned int nbytes = 0;
    std::uint64_t addr = tx.get_address();
    std::uint64_t end = addr + tx.get_data_length();

    while(addr < end) {
        std::size_t idx = addr / m_cell_stride;
        std::uint64_t offset = addr % m_cell_stride;

        if(offset < m_cell_size) {
            std::uint8_t* data = tx.get_data_ptr() + addr - tx.get_address();
            std::uint64_t len = std::min(m_cell_size - offset, end - addr);
            if(tx.is_read())
                do_read(idx, offset, len, data, info.is_debug);
            if(tx.is_write())
                do_write(idx, offset, len, data, info.is_debug);
            nbytes += len;
        }

        addr = (idx + 1) * m_cell_stride;
    }

    if(nbytes > 0 && tx.get_response_status() == tlm::TLM_INCOMPLETE_RESPONSE)
        tx.set_response_status(tlm::TLM_OK_RESPONSE);

    return nbytes;
}

tlm::tlm_response_status reg_base::check_access(const tlm::tlm_generic_payload& tx, const tlm_sbi& info) const {
    if(info.is_debug)
        return tlm::TLM_OK_RESPONSE;

    if(tx.is_read() && !is_readable())
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    if(tx.is_write() && !is_writeable())
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    if(tx.get_data_length() < m_minsize || tx.get_data_length() > m_maxsize)
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    if(m_aligned && (m_minsize > 0) && (tx.get_address() % m_minsize))
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    if(m_privilege > info.privilege)
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    if(m_secure && !info.is_secure)
        return tlm::TLM_COMMAND_ERROR_RESPONSE;

    return tlm::TLM_OK_RESPONSE;
}

unsigned int reg_base::receive(tlm::tlm_generic_payload& tx, const tlm_sbi& info) {
    std::uint64_t addr = tx.get_address();
    std::uint64_t size = tx.get_data_length();
    std::uint64_t strw = tx.get_streaming_width();

    SCC_PCIE_ERROR_ON(strw != size, "invalid transaction streaming setup");

    if(addr >= get_size())
        return 0;

    std::uint64_t limit = std::min(addr + size, get_size());
    std::uint64_t length = limit - addr;

    if(!info.is_debug) {
        if(tx.is_read() && m_rsync && m_host)
            m_host->sync();
        if(tx.is_write() && m_wsync && m_host)
            m_host->sync();
    }

    tx.set_streaming_width(length);
    tx.set_data_length(length);

    unsigned int nbytes = do_receive(tx, info);

    tx.set_data_length(size);
    tx.set_streaming_width(strw);

    return nbytes;
}

std::string reg_base::str() {
    std::stringstream ss;
    if(m_cell_size > sizeof(std::uint64_t))
        return "unknown";

    for(std::uint64_t i = 0; i < m_cell_count; i++) {
        std::uint64_t val = 0;
        do_read(i, 0, m_cell_size, (std::uint8_t*)&val, true);
        ss << fmt::sprintf("0x%0*llx", (int)m_cell_size * 2, val);
        if(i < m_cell_count - 1)
            ss << " ";
    }

    return ss.str();
}

void reg_base::assign(const std::vector<std::string>& sv) {
    if(m_cell_size > sizeof(std::uint64_t))
        return;

    std::uint64_t size = sv.size();

    if(size < m_cell_count) {
        SCCWARN(name()) << fmt::sprintf("register %s has not enough initializers", name());
    } else if(size > m_cell_count) {
        SCCWARN(name()) << fmt::sprintf("register %s has too many initializers", name());
    }

    for(std::uint64_t i = 0; i < std::min(m_cell_count, size); i++) {
        std::uint64_t val = std::stoull(sv[i], nullptr, 0);
        do_write(i, 0, m_cell_size, (std::uint8_t*)&val, true);
    }
}

reg_bank::reg_bank(const char* name)
: sc_core::sc_object(name)
, m_aligned_only()
, m_natural_only()
, m_access_size()
, m_regs()
, m_offsets()
, m_max_size() {
    // nothing to do
}

reg_bank::~reg_bank() {
    // nothing to do
}

bool reg_bank::contains(const reg_base& reg) const { return offset_of(reg).has_value(); }

bool reg_bank::contains(const std::string& regnm) const { return offset_of(regnm).has_value(); }

std::optional<std::uint64_t> reg_bank::offset_of(const reg_base& reg) const {
    auto it = m_offsets.find(&reg);
    if(it != m_offsets.end())
        return it->second;
    return std::nullopt;
}

std::optional<std::uint64_t> reg_bank::offset_of(const std::string& regnm) const {
    auto it = std::find_if(m_regs.begin(), m_regs.end(), [&regnm](const auto& entry) { return regnm == entry.second->name(); });
    if(it != m_regs.end())
        return it->first;
    return std::nullopt;
}

void reg_bank::aligned_accesses_only(bool set) {
    m_aligned_only = set;
    for(auto [_, reg] : m_regs)
        reg->aligned_accesses_only(set);
}

void reg_bank::natural_accesses_only(bool set) {
    m_natural_only = set;
    for(auto [_, reg] : m_regs)
        reg->natural_accesses_only(set);
}

void reg_bank::set_access_size(std::uint64_t min, std::uint64_t max) {
    m_access_size = std::pair(min, max);
    for(auto [_, reg] : m_regs)
        reg->set_access_size(min, max);
}

void reg_bank::collect(std::vector<reg_base*>& regs) {
    for(const auto& [addr, reg] : m_regs)
        regs.push_back(reg);
}

void reg_bank::reset() {
    for(const auto& [addr, reg] : m_regs)
        reg->reset();
}

void reg_bank::insert(reg_base* reg, std::uint64_t offset) {
    SCC_PCIE_ERROR_ON(m_offsets.count(reg), "register %s already in bank %s", reg->name(), name());

    std::uint64_t lo = offset >= m_max_size ? offset - m_max_size + 1 : 0;
    std::uint64_t hi = offset + reg->get_size();
    auto first = m_regs.lower_bound(lo);
    auto last = hi < offset ? m_regs.end() : m_regs.lower_bound(hi);
    for(auto it = first; it != last; it++) {
        const auto& [addr, other] = *it;
        if(overlaps(*reg, offset, *other, addr)) {
            SCC_PCIE_ERROR("register %s at 0x%llx overlaps with %s at 0x%llx", reg->name(), offset, other->name(), addr);
        }
    }

    m_regs[offset] = reg;
    m_offsets[reg] = offset;
    m_max_size = std::max(m_max_size, reg->get_size());

    if(m_aligned_only)
        reg->aligned_accesses_only(*m_aligned_only);
    if(m_natural_only)
        reg->natural_accesses_only(*m_natural_only);
    if(m_access_size)
        reg->set_access_size(m_access_size->first, m_access_size->second);
}

void reg_bank::remove(reg_base* reg) {
    auto it = m_offsets.find(reg);
    if(it == m_offsets.end())
        return;

    m_regs.erase(it->second);
    m_offsets.erase(it);
}

unsigned int reg_bank::receive(tlm::tlm_generic_payload& tx, const tlm_sbi& sbi) {
    if(m_regs.empty())
        return 0;

    unsigned int num_bytes = 0;

    std::uint64_t addr = tx.get_address();
    std::uint64_t size = tx.get_data_length();
    std::uint64_t strw = tx.get_streaming_width();
    std::uint8_t* data = tx.get_data_ptr();

    std::uint64_t limit = addr + size;
    auto last = m_regs.lower_bound(limit);

    for(auto it = last; it != m_regs.begin();) {
        --it;

        std::uint64_t base = it->first;
        reg_base* reg = it->second;

        if(reg && check_access(*reg, base, tx, sbi)) {
            std::uint64_t start = std::max(addr, base);
            std::uint64_t end = std::min(limit, base + reg->get_size());

            tx.set_address(start - base);
            tx.set_data_length(end - start);
            tx.set_streaming_width(end - start);
            tx.set_data_ptr(data + start - addr);

            num_bytes += reg->receive(tx, sbi);

            tx.set_address(addr);
            tx.set_data_length(size);
            tx.set_streaming_width(strw);
            tx.set_data_ptr(data);

            if(tx.is_response_ok() && reg->is_natural_accesses_only())
                break;
        }

        if(num_bytes >= size)
            break;
    }

    return num_bytes;
}

bool reg_bank::check_access(const reg_base& reg, std::uint64_t off, tlm::tlm_generic_payload& tx, const tlm_sbi& sbi) const {
    if(!overlaps(reg, off, tx))
        return false;

    auto rs = reg.check_access(tx, sbi);
    if(rs < tlm::TLM_INCOMPLETE_RESPONSE)
        tx.set_response_status(rs);

    if(tx.get_response_status() < tlm::TLM_INCOMPLETE_RESPONSE)
        return false;

    return true;
}

bool reg_bank::overlaps(const reg_base& reg, std::uint64_t off, const range& r) const {
    if(r.end < off || r.start >= off + reg.get_size())
        return false;

    if(reg.get_cell_size() == reg.get_cell_stride())
        return true;

    for(std::uint64_t i = 0; i < reg.get_cell_count(); i++) {
        range cell;
        cell.start = off + i * reg.get_cell_stride();
        cell.end = cell.start + reg.get_cell_size() - 1;
        if(r.overlaps(cell))
            return true;
    }

    return false;
}

bool reg_bank::overlaps(const reg_base& reg0, std::uint64_t off0, const reg_base& reg1, std::uint64_t off1) const {
    if(reg0.get_cell_size() == reg0.get_cell_stride())
        return overlaps(reg1, off1, range(off0, off0 + reg0.get_size() - 1));

    if(reg1.get_cell_size() == reg1.get_cell_stride())
        return overlaps(reg0, off0, range(off1, off1 + reg1.get_size() - 1));

    for(std::uint64_t i = 0; i < reg0.get_cell_count(); i++) {
        range cell;
        cell.start = off0 + i * reg0.get_cell_stride();
        cell.end = cell.start + reg0.get_cell_size() - 1;
        if(overlaps(reg1, off1, cell))
            return true;
    }

    return false;
}

} // namespace scc::pcie::details
