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

#ifndef SCC_PCIE_DETAILS_TLM_EXMON_H
#define SCC_PCIE_DETAILS_TLM_EXMON_H

#include "scc/pcie/details/types.h"
#include <systemc>
#include <tlm>
#include "scc/pcie/details/range.h"

#include "scc/pcie/details/tlm_sbi.h"
#include "scc/pcie/details/tlm_dmi_cache.h"

namespace scc::pcie::details {

struct exlock {
    int cpu;
    range addr;
};

class tlm_exmon
{
private:
    std::vector<exlock> m_locks;

public:
    const std::vector<exlock> get_locks() const { return m_locks; }

    tlm_exmon() = default;
    virtual ~tlm_exmon() = default;

    bool has_lock(int cpu, const range& r) const;
    bool add_lock(int cpu, const range& r);

    void break_locks(int cpu);
    void break_locks(const range& r);

    bool update(tlm::tlm_generic_payload& tx);

    bool override_dmi(const tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi);
};

} // namespace scc::pcie::details

#endif
