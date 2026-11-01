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

#ifndef SCC_PCIE_DETAILS_RANGE_H
#define SCC_PCIE_DETAILS_RANGE_H

#include <systemc>
#include <tlm>
#include "scc/pcie/details/types.h"
#include <limits>

namespace scc::pcie::details {

struct range {
    std::uint64_t start;
    std::uint64_t end;

    std::uint64_t length() const;

    bool includes(const std::uint64_t addr) const;
    bool includes(const range& other) const;
    bool inside(const range& other) const;
    bool overlaps(const range& other) const;
    bool connects(const range& other) const;

    range intersect(const range& other) const;

    range();
    range(std::uint64_t start, std::uint64_t end);
    range(const tlm::tlm_generic_payload& tx);
    range(const tlm::tlm_dmi& dmi);

    bool operator==(const range& other) const;
    bool operator!=(const range& other) const;
    bool operator<(const range& other) const;
    bool operator>(const range& other) const;

    range& operator+=(std::uint64_t offset);
    range& operator-=(std::uint64_t offset);

    range operator+(std::uint64_t offset) const;
    range operator-(std::uint64_t offset) const;
};

SCC_PCIE_TYPEINFO(range);

inline std::uint64_t range::length() const { return end - start + 1; }

inline bool range::includes(const std::uint64_t addr) const { return addr >= start && addr <= end; }

inline bool range::includes(const range& other) const { return includes(other.start) && includes(other.end); }

inline bool range::inside(const range& other) const { return other.includes(*this); }

inline bool range::overlaps(const range& other) const { return other.end >= start && other.start <= end; }

inline bool range::connects(const range& other) const { return other.start == end + 1 || start == other.end + 1; }

inline range range::intersect(const range& other) const {
    if(!overlaps(other))
        return range(0, 0);
    return range(std::max(start, other.start), std::min(end, other.end));
}

inline range::range()
: start(0)
, end(0) {
    // nothing to do
}

inline range::range(std::uint64_t s, std::uint64_t e)
: start(s)
, end(e) {
    SCC_PCIE_ERROR_ON(e < s && s - e > 1, "invalid range: %016llx..%016llx", s, e);
}

inline range::range(const tlm::tlm_generic_payload& tx)
: start(tx.get_address())
, end(tx.get_address() + std::max<std::uint64_t>(tx.get_streaming_width() ? tx.get_streaming_width() : tx.get_data_length(), 1) - 1) {}

inline range::range(const tlm::tlm_dmi& dmi)
: start(dmi.get_start_address())
, end(dmi.get_end_address()) {}

inline bool range::operator==(const range& other) const { return start == other.start && end == other.end; }

inline bool range::operator!=(const range& other) const { return start != other.start || end != other.end; }

inline bool range::operator<(const range& other) const { return end < other.start; }

inline bool range::operator>(const range& other) const { return start > other.end; }

inline range& range::operator+=(std::uint64_t offset) {
    SCC_PCIE_ERROR_ON(end + offset < end, "range overflow");
    start += offset;
    end += offset;
    return *this;
}

inline range& range::operator-=(std::uint64_t offset) {
    SCC_PCIE_ERROR_ON(offset > start, "range underflow");
    start -= offset;
    end -= offset;
    return *this;
}

inline range range::operator+(std::uint64_t offset) const {
    range r(*this);
    r += offset;
    return r;
}

inline range range::operator-(std::uint64_t offset) const {
    range r(*this);
    r -= offset;
    return r;
}

inline std::istream& operator>>(std::istream& is, scc::pcie::details::range& r) {
    std::string s;
    is >> s;
    std::uint64_t start = 0, end = 0;
    if(sscanf(s.c_str(), "0x%llx..0x%llx", &start, &end) == 2) {
        r.start = start;
        r.end = end;
    } else
        is.setstate(std::ios::failbit);
    return is;
}

inline std::ostream& operator<<(std::ostream& os, const scc::pcie::details::range& r) {
    int w = os.width(0);
    char f = os.fill(' ');

    if(w == 0)
        w = r.end > std::numeric_limits<uint32_t>::max() ? 16 : 8;
    if(f == ' ')
        f = '0';

    os << "0x" << std::hex << std::setw(w) << std::setfill(f) << r.start << "..0x" << std::hex << std::setw(w) << std::setfill(f) << r.end;
    return os;
}

} // namespace scc::pcie::details

#endif
