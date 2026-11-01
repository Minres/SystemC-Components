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

#ifndef SCC_PCIE_GENERIC_CLOCK_H
#define SCC_PCIE_GENERIC_CLOCK_H

#include <systemc>
#include <tlm>
#include "scc/pcie/details/types.h"


namespace scc {
namespace generic {

class clock : public sc_core::sc_module {
public:
    cci::cci_param<std::uint64_t> hz;
    sc_core::sc_signal<sc_core::sc_time> clk;

    clock() = delete;

    clock(const clock&) = delete;

    clock(const sc_core::sc_module_name& nm, std::uint64_t hz);
    virtual ~clock();
    const char* kind() const override { return "scc::generic::clock"; }
};

} // namespace generic
} // namespace scc

#endif
