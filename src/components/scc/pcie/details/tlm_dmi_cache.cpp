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

#include "scc/pcie/details/tlm_dmi_cache.h"

namespace scc::pcie::details {
using namespace pci;

static bool dmi_is_mergeable(const tlm::tlm_dmi& a, const tlm::tlm_dmi& b) {
    if(a.get_granted_access() != b.get_granted_access())
        return false;
    if(a.get_read_latency() != b.get_read_latency())
        return false;
    if(a.get_write_latency() != b.get_write_latency())
        return false;

    const range ra(a);
    const range rb(b);
    if(!ra.overlaps(rb) && !ra.connects(rb))
        return false;

    unsigned char* ptr1 = a.get_dmi_ptr();
    unsigned char* ptr2 = b.get_dmi_ptr();
    if(ptr1 + b.get_start_address() - a.get_start_address() != ptr2)
        return false;
    return true;
}

static tlm::tlm_dmi dmi_merge(const tlm::tlm_dmi& a, const tlm::tlm_dmi& b) {
    assert(dmi_is_mergeable(a, b));

    tlm::tlm_dmi result = a;
    if(b.get_end_address() > result.get_end_address())
        result.set_end_address(b.get_end_address());
    if(b.get_start_address() < result.get_start_address())
        dmi_set_start_address(result, b.get_start_address());

    return result;
}

tlm_dmi_cache::tlm_dmi_cache()
: m_limit(16)
, m_entries() {
    // nothing to do
}

tlm_dmi_cache::~tlm_dmi_cache() {
    // nothing to do
}

void tlm_dmi_cache::insert_locked(const tlm::tlm_dmi& dmi) {
    tlm::tlm_dmi merged(dmi);
    while(true) {
        std::vector<tlm::tlm_dmi>::iterator it = std::find_if(
            m_entries.begin(), m_entries.end(), [merged](const tlm::tlm_dmi& entry) -> bool { return dmi_is_mergeable(merged, entry); });

        if(it == m_entries.end()) {
            m_entries.insert(m_entries.begin(), merged);
            break;
        }

        merged = dmi_merge(merged, *it);
        m_entries.erase(it, it + 1);
    };

    if(m_entries.size() > m_limit)
        m_entries.resize(m_limit);
}

void tlm_dmi_cache::insert(const tlm::tlm_dmi& dmi) {
    std::lock_guard<std::mutex> guard(m_mtx);
    insert_locked(dmi);
}

bool tlm_dmi_cache::invalidate(std::uint64_t start, std::uint64_t end) { return invalidate(range(start, end)); }

bool tlm_dmi_cache::invalidate(const range& r) {
    std::lock_guard<std::mutex> guard(m_mtx);
    std::vector<tlm::tlm_dmi> entries(m_entries.rbegin(), m_entries.rend());
    m_entries.clear();

    std::size_t invalidations = 0;

    for(const tlm::tlm_dmi& dmi : entries) {
        if(!r.overlaps(dmi)) {
            insert_locked(dmi);
            continue;
        }

        invalidations++;

        if(r.start > 0) {
            tlm::tlm_dmi front(dmi);
            front.set_end_address(r.start - 1);
            if(front.get_start_address() < front.get_end_address())
                insert_locked(front);
        }

        if(r.end != (std::uint64_t)-1) {
            tlm::tlm_dmi back(dmi);
            dmi_set_start_address(back, r.end + 1);
            if(back.get_start_address() < back.get_end_address())
                insert_locked(back);
        }
    }

    return invalidations > 0;
}

bool tlm_dmi_cache::lookup(const range& r, ::pci::pci_access rwx, tlm::tlm_dmi& out) {
    std::lock_guard<std::mutex> guard(m_mtx);
    for(unsigned int i = 0; i < m_entries.size(); i++) {
        if(r.inside(m_entries[i]) && dmi_check_access(m_entries[i], rwx)) {
            std::swap(m_entries[i], m_entries[0]);
            out = m_entries[0];
            return true;
        }
    }

    return false;
}

} // namespace scc::pcie::details
