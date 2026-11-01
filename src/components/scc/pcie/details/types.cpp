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

#include "scc/pcie/details/types.h"

namespace scc::pcie::details {

std::istream& operator>>(std::istream& is, endianess& endian) {
    std::string str;
    is >> str;
    str = util::str_tolower(str);

    if (str == "big")
        endian = ENDIAN_BIG;
    else if (str == "little")
        endian = ENDIAN_LITTLE;
    else
        endian = ENDIAN_UNKNOWN;

    return is;
}

std::ostream& operator<<(std::ostream& os, endianess e) {
    switch (e) {
    case ENDIAN_LITTLE:
        return os << "little";
    case ENDIAN_BIG:
        return os << "big";
    default:
        return os << "unknown";
    }
}

std::istream& operator>>(std::istream& is, alignment& a) {
    std::string s;
    is >> s;
    if (s.empty()) {
        a = PCIE_ALIGN_NONE;
        return is;
    }

    char* endp;
    std::uint64_t val = strtoull(s.c_str(), &endp, 0);
    if (val == 0) {
        a = PCIE_ALIGN_NONE;
        return is;
    }

    a = (alignment)ctz(val);

    switch (*endp) {
    case 'k':
    case 'K':
        a = (alignment)(a + 10);
        break;
    case 'm':
    case 'M':
        a = (alignment)(a + 20);
        break;
    case 'g':
    case 'G':
        a = (alignment)(a + 30);
        break;
    default:
        a = PCIE_ALIGN_NONE;
        break;
    }

    return is;
}

std::ostream& operator<<(std::ostream& os, alignment a) {
    if (a == PCIE_ALIGN_NONE)
        return os << "unaligned";
    if (a >= 30)
        return os << (1ull << (a - 30)) << "G";
    if (a >= 20)
        return os << (1ull << (a - 20)) << "M";
    if (a >= 10)
        return os << (1ull << (a - 10)) << "k";
    return os << (1ull << a);
}

} // namespace scc::pcie::details
