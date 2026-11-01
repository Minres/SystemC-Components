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

#ifndef SCC_PCIE_DETAILS_TYPES_H
#define SCC_PCIE_DETAILS_TYPES_H

#include <iostream>

#include <cassert>
#include <cci_configuration>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <fmt/printf.h>
#include <limits.h>
#include <limits>
#include <pci/pci.h>
#include <scc/report.h>
#include <sstream>
#include <string>
#include <type_traits>
#include <util/ities.h>

#if defined(_MSC_VER)
#pragma warning(disable : 4200) // nonstandard extension used
#pragma warning(disable : 4244) // implicit cast to smaller type
#pragma warning(disable : 4267) // return cast to smaller type
#pragma warning(disable : 4996) // deprecated stdlib warnings
#endif

// Fatal errors use SCC's SystemC reporting policy. Recoverable reports throw.
#define SCC_PCIE_ERROR(...)                                                                                                                \
    do {                                                                                                                                   \
        SCCFATAL("scc/pcie") << fmt::sprintf(__VA_ARGS__);                                                                                 \
        std::abort();                                                                                                                      \
    } while(false)
#define SCC_PCIE_ERROR_ON(cond, ...)                                                                                                       \
    do {                                                                                                                                   \
        if(cond)                                                                                                                           \
            SCC_PCIE_ERROR(__VA_ARGS__);                                                                                                   \
    } while(false)
#define SCC_PCIE_REPORT(...) throw std::runtime_error(fmt::sprintf(__VA_ARGS__))
#define SCC_PCIE_REPORT_ON(cond, ...)                                                                                                      \
    do {                                                                                                                                   \
        if(cond) {                                                                                                                         \
            SCC_PCIE_REPORT(__VA_ARGS__);                                                                                                  \
        }                                                                                                                                  \
    } while(false)

namespace scc::pcie::details {

inline constexpr std::uint64_t U64_MAX = std::numeric_limits<std::uint64_t>::max();
inline constexpr std::uint64_t Hz = 1, kHz = 1000, MHz = 1000000, GHz = 1000000000;

template <typename T> struct typeinfo {
    static const char* name() { return "unknown"; }
};

template <typename T> inline const char* type_name() { return typeinfo<T>::name(); }

#define SCC_PCIE_TYPEINFO(T)                                                                                                               \
    template <> struct typeinfo<T> {                                                                                                       \
        static const char* name() { return #T; }                                                                                           \
    }

SCC_PCIE_TYPEINFO(std::uint8_t);
SCC_PCIE_TYPEINFO(std::uint16_t);
SCC_PCIE_TYPEINFO(std::uint32_t);
SCC_PCIE_TYPEINFO(std::uint64_t);

SCC_PCIE_TYPEINFO(std::int8_t);
SCC_PCIE_TYPEINFO(std::int16_t);
SCC_PCIE_TYPEINFO(std::int32_t);
SCC_PCIE_TYPEINFO(std::int64_t);

SCC_PCIE_TYPEINFO(bool);
SCC_PCIE_TYPEINFO(float);
SCC_PCIE_TYPEINFO(double);
SCC_PCIE_TYPEINFO(std::string);

// C++17 lacks the bit utilities added to later language standards.
constexpr std::uint64_t bit(std::size_t offset) { return offset < 64 ? std::uint64_t(1) << offset : 0; }
constexpr std::uint64_t bitmask(std::size_t width, std::size_t offset = 0) {
    return offset >= 64 ? 0 : (width >= 64 ? U64_MAX : (bit(width) - 1)) << offset;
}

template <typename T> constexpr T bswap(T value) {
    std::make_unsigned_t<T> input = static_cast<std::make_unsigned_t<T>>(value), result = 0;
    for(std::size_t i = 0; i < sizeof(T); ++i) {
        result = (result << 8) | (input & 0xff);
        input >>= 8;
    }
    return static_cast<T>(result);
}

template <typename T> constexpr unsigned ctz(T value) {
    auto bits = static_cast<std::make_unsigned_t<T>>(value);
    unsigned count = 0;
    while(count < sizeof(T) * CHAR_BIT && !(bits & 1)) {
        ++count;
        bits >>= 1;
    }
    return count;
}

// Restore stream formatting after printing protocol payloads.
class stream_guard {
    std::ostream& m_stream;
    std::ios::fmtflags m_flags;

public:
    explicit stream_guard(std::ostream& stream)
    : m_stream(stream)
    , m_flags(stream.flags()) {}
    ~stream_guard() { m_stream.flags(m_flags); }
};

inline bool is_set(int flags, int set) { return (flags & set) == set; }

inline bool is_read_allowed(int a) { return is_set(a, ::pci::PCI_ACCESS_READ); }

inline bool is_write_allowed(int a) { return is_set(a, ::pci::PCI_ACCESS_WRITE); }

enum endianess {
    ENDIAN_UNKNOWN = 0,
    ENDIAN_LITTLE = 1,
    ENDIAN_BIG = 2,
};

SCC_PCIE_TYPEINFO(endianess);

std::istream& operator>>(std::istream& is, endianess& e);
std::ostream& operator<<(std::ostream& os, endianess e);

constexpr endianess host_endian() { return util::endian::little ? ENDIAN_LITTLE : ENDIAN_BIG; }

enum address_space : unsigned int {
    PCIE_AS_DEFAULT = 0u,
    PCIE_AS_GLOBAL = ~0u,
};

enum alignment {
    PCIE_ALIGN_NONE = 0,
    PCIE_ALIGN_1K = 10,
    PCIE_ALIGN_2K = 11,
    PCIE_ALIGN_4K = 12,
    PCIE_ALIGN_8K = 13,
    PCIE_ALIGN_16K = 14,
    PCIE_ALIGN_32K = 15,
    PCIE_ALIGN_64K = 16,
    PCIE_ALIGN_128K = 17,
    PCIE_ALIGN_256K = 18,
    PCIE_ALIGN_512K = 19,
    PCIE_ALIGN_1M = 20,
    PCIE_ALIGN_2M = 21,
    PCIE_ALIGN_4M = 22,
    PCIE_ALIGN_8M = 23,
    PCIE_ALIGN_16M = 24,
    PCIE_ALIGN_32M = 25,
    PCIE_ALIGN_64M = 26,
    PCIE_ALIGN_128M = 27,
    PCIE_ALIGN_256M = 28,
    PCIE_ALIGN_512M = 29,
    PCIE_ALIGN_1G = 30,
};

SCC_PCIE_TYPEINFO(alignment);

std::istream& operator>>(std::istream& is, alignment& a);
std::ostream& operator<<(std::ostream& os, alignment a);

template <typename T> constexpr bool is_aligned(T addr, alignment a) { return ((std::uint64_t)addr & ((1ull << a) - 1)) == 0; }

// Preserve the textual configuration format of the extracted enum types.
template <typename T> struct pcie_enum_cci_converter {
    static bool pack(cci::cci_value::reference dst, const T& value) {
        std::ostringstream os;
        os << value;
        return cci::cci_value_converter<std::string>::pack(dst, os.str());
    }
    static bool unpack(T& value, cci::cci_value::const_reference src) {
        if(src.is_string()) {
            std::istringstream is(src.get_string());
            return static_cast<bool>(is >> value);
        }
        int number;
        if(!cci::cci_value_converter<int>::unpack(number, src))
            return false;
        value = static_cast<T>(number);
        return true;
    }
};

} // namespace scc::pcie::details

CCI_OPEN_NAMESPACE_
template <> struct cci_value_converter<scc::pcie::details::endianess> : scc::pcie::details::pcie_enum_cci_converter<scc::pcie::details::endianess> {};
CCI_CLOSE_NAMESPACE_


#endif
