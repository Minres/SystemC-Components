/*******************************************************************************
 * Copyright 2024 MINRES Technologies GmbH
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *******************************************************************************/

#ifndef CXS_CXS_TLM_H
#define CXS_CXS_TLM_H

#include "scc/ordered_semaphore.h"
#include "tlm/scc/pe/intor_if.h"
#include "util/delegate.h"
#include <cci_configuration>
#include <cstdint>
#include <scc/cci_param_restricted.h>
#include <scc/peq.h>
#include <scc/report.h>
#include <scc/sc_variable.h>
#include <sysc/kernel/sc_module_name.h>
#include <tlm/nw/tlm_network_gp.h>
#include <tlm/nw/tlm_network_sockets.h>
#include <tlm/scc/tlm_gp_shared.h>
#include <tlm/scc/tlm_mm.h>
#include <util/attributes.h>

//! @brief Credit Link Interface Protocol (CLIP) TLM utilities
//! Provides network payloads for flit, credit, and credit-return commands, along with
//! initiator and target sockets parameterized by PHIT width and binding count.
//! Includes shared payload ownership, memory management, and transaction recording support.
namespace clip {
enum class clip_cmd { FLIT, CREDIT, CRDRTN };

struct clip_payload : public tlm::nw::tlm_network_payload<clip_cmd> {
    clip_payload() = default;

    explicit clip_payload(tlm::nw::tlm_base_mm_interface* mm)
    : tlm::nw::tlm_network_payload<clip_cmd>(mm) {}

    clip_payload& operator=(const clip_payload& x) = default;
};

struct clip_types {
    using tlm_payload_type = clip_payload;
    using tlm_phase_type = ::tlm::tlm_phase;
};

bool register_extensions();
extern bool registered;

} // namespace clip

namespace tlm {
namespace scc {
// provide needed info for SCC memory manager
template <> struct tlm_mm_traits<clip::clip_types> {
    using mm_if_type = tlm::nw::tlm_base_mm_interface;
    using payload_base = tlm::nw::tlm_network_payload_base;
};
} // namespace scc
} // namespace tlm

namespace clip {
template <unsigned PHITWIDTH = 256, int N = 1>
using clip_initiator_socket = tlm::nw::tlm_network_initiator_socket<PHITWIDTH, clip_cmd, clip_types, N>;
template <unsigned PHITWIDTH = 256, int N = 1>
using clip_target_socket = tlm::nw::tlm_network_target_socket<PHITWIDTH, clip_cmd, clip_types, N>;
using clip_shared_ptr = tlm::scc::tlm_payload_shared_ptr<clip_payload>;
using clip_mm = tlm::scc::tlm_mm<clip_types, false>;

class clip_initiator_b : public sc_core::sc_module,
                         public tlm::nw::tlm_network_bw_transport_if<clip_types>,
                         public tlm::scc::pe::intor_fw_nb_t<clip_types::tlm_payload_type> {
public:
    using payload_type = clip_types::tlm_payload_type;
    using phase_type = clip_types::tlm_phase_type;

    sc_core::sc_in<sc_core::sc_time> clk_i{"clk_i"};

    sc_core::sc_export<tlm::scc::pe::intor_fw_nb_t<payload_type>> fw_i{"fw_i"};

    sc_core::sc_port<tlm::scc::pe::intor_bw_nb_t<payload_type>, 1, sc_core::SC_ZERO_OR_MORE_BOUND> bw_o{"bw_o"};

protected:
    clip_initiator_b(sc_core::sc_module_name const& nm, unsigned phitwidth = 256)
    : sc_core::sc_module(nm)
    , phitwidth(phitwidth) {
        fw_i(*this);
        SC_METHOD(process_peq);
        sensitive << fw_peq.event();
        dont_initialize();
    }

    void transport(payload_type& payload, bool lt_transport = false) override;

    void snoop_resp(payload_type& payload, bool sync = false) override;

    tlm::tlm_sync_enum nb_transport_bw(payload_type& trans, phase_type& phase, sc_core::sc_time& t) override;

    void process_peq();

    using nb_transport_fw_sig = tlm::tlm_sync_enum(payload_type&, phase_type&, sc_core::sc_time& t);
    util::delegate<nb_transport_fw_sig> nb_transport_fw;
    scc::peq<clip_shared_ptr> fw_peq{"fw_peq"};
    scc::ordered_semaphore credit_received{"credit_received", 0};
    const unsigned phitwidth;
};

template <unsigned PHITWIDTH = 256, int N = 1> class clip_initiator : public clip_initiator_b {
public:
    using this_class = clip_initiator<PHITWIDTH, N>;
    using base = clip_initiator_b;

    using payload_type = base::payload_type;
    using phase_type = base::phase_type;

    clip_initiator_socket<PHITWIDTH, N> sckt{"sckt"};
    /**
     * @brief the constructor
     * @param socket reference to the initiator socket used to send and receive transactions
     */
    clip_initiator(const sc_core::sc_module_name& nm)
    : clip_initiator_b(nm, PHITWIDTH) {
        sckt(*this);
        nb_transport_fw = util::delegate<base::nb_transport_fw_sig>::from<this_class, &this_class::nb_fw>(this);
    }

    clip_initiator() = delete;

    clip_initiator(clip_initiator const&) = delete;

    clip_initiator(clip_initiator&&) = delete;

    clip_initiator& operator=(clip_initiator const&) = delete;

    clip_initiator& operator=(clip_initiator&&) = delete;

private:
    tlm::tlm_sync_enum nb_fw(payload_type& payload, phase_type& phase, sc_core::sc_time& t) {
        return sckt->nb_transport_fw(payload, phase, t);
    }
};

class clip_target_b : public sc_core::sc_module,
                      public tlm::nw::tlm_network_fw_transport_if<clip_types>,
                      public tlm::scc::pe::intor_bw_nb_t<clip_types::tlm_payload_type> {
public:
    using payload_type = clip_types::tlm_payload_type;
    using phase_type = clip_types::tlm_phase_type;

    sc_core::sc_in<sc_core::sc_time> clk_i{"clk_i"};

    sc_core::sc_port<tlm::scc::pe::intor_fw_nb_t<payload_type>> fw_o{"fw_o"};

    sc_core::sc_export<tlm::scc::pe::intor_bw_nb_t<payload_type>> bw_i{"bw_i"};

protected:
    clip_target_b(sc_core::sc_module_name const& nm, unsigned max_credits, unsigned phitwidth = 256)
    : sc_core::sc_module(nm)
    , credit_avail("credit_avail", max_credits)
    , phitwidth(phitwidth)
    , handle_credit_return(max_credits > 0) {
        bw_i(*this);
        if(handle_credit_return) {
            SC_METHOD(process_crd);
            sensitive << credit_avail.get_post_event();
        }
    }

    unsigned transport(payload_type& payload) override;

    tlm::tlm_sync_enum nb_transport_fw(payload_type& trans, phase_type& phase, sc_core::sc_time& t) override;

    void b_transport(payload_type&, sc_core::sc_time&) override { SCCFATAL(SCMOD) << "blocking transport is not supported"; }

    unsigned transport_dbg(payload_type&) override { return 0; }

    void process_crd();

    scc::ordered_semaphore credit_avail{"credit_avail", 0};
    using nb_transport_bw_sig = tlm::tlm_sync_enum(payload_type&, phase_type&, sc_core::sc_time& t);
    util::delegate<nb_transport_bw_sig> nb_transport_bw;
    const unsigned phitwidth;
    const bool handle_credit_return{true};
};

template <unsigned PHITWIDTH = 256, int N = 1> class clip_target : public clip_target_b {
public:
    using this_class = clip_target<PHITWIDTH, N>;
    using base = clip_target_b;

    using payload_type = base::payload_type;
    using phase_type = base::phase_type;

    clip_target_socket<PHITWIDTH, N> sckt{"sckt"};
    /**
     * @brief the constructor
     * @param socket reference to the target socket used to send and receive transactions
     * @param max_credits initial credits, or zero for externally supplied credits
     */
    clip_target(const sc_core::sc_module_name& nm, unsigned max_credits)
    : clip_target_b(nm, max_credits, PHITWIDTH) {
        sckt(*this);
        nb_transport_bw = util::delegate<base::nb_transport_bw_sig>::from<this_class, &this_class::nb_bw>(this);
    }

    clip_target() = delete;

    clip_target(clip_target const&) = delete;

    clip_target(clip_target&&) = delete;

    clip_target& operator=(clip_target const&) = delete;

    clip_target& operator=(clip_target&&) = delete;

private:
    tlm::tlm_sync_enum nb_bw(payload_type& payload, phase_type& phase, sc_core::sc_time& t) {
        return sckt->nb_transport_bw(payload, phase, t);
    }
};
} // namespace clip

#ifdef HAS_SCV
#include <scv.h>
#ifndef SCVNS
#define SCVNS
#endif
#else
#include <scv-tr.h>
#ifndef SCVNS
#define SCVNS ::scv_tr::
#endif
#endif
namespace tlm {
//! @brief SCC TLM utilities
namespace nw {
//! @brief SCC SCV4TLM classes and functions
namespace scv {

void record(SCVNS scv_tr_handle& handle, clip::clip_payload const& o);
}
} // namespace nw
} // namespace tlm
#endif // CXS_CXS_TLM_H
