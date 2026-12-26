/*
 * Copyright 2020 Arteris IP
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
 */

#include "clip/clip_tlm.h"
#include "scc/report.h"
#include "tlm/nw/tlm_network_sockets.h"
#include <fmt/format.h>
#include <limits>
#include <sysc/kernel/sc_simcontext.h>
#include <sysc/kernel/sc_spawn.h>
#include <sysc/kernel/sc_spawn_options.h>
#include <sysc/kernel/sc_time.h>
#include <tlm/scc/scv/tlm_extension_recording_registry.h>
#include <tlm/scc/tlm_id.h>
#include <tlm_core/tlm_2/tlm_2_interfaces/tlm_fw_bw_ifs.h>

namespace clip {
using namespace tlm::scc::scv;

clip_initiator_b::clip_initiator_b(sc_core::sc_module_name const& nm, unsigned phitwidth)
: sc_core::sc_module(nm)
, phitwidth(phitwidth) {
    fw_i(*this);
#if IEEE_1666_SYSTEMC <= 201101L
    SC_HAS_PROCESS(clip_initiator_b);
#endif
    SC_METHOD(process_peq);
    sensitive << fw_peq.event();
    dont_initialize();
}
void clip_initiator_b::transport(payload_type& payload, bool lt_transport) {
    assert(payload.has_mm() && "payload must have a memory manager");
    // align to clock edge
    auto diff = sc_core::sc_time_stamp() % clk_i->read();
    if(diff.value() != 0) {
        diff = clk_i->read() - diff;
    }
    fw_peq.notify(&payload, diff);
}

void clip_initiator_b::process_peq() {
    if(!fw_peq.has_next()) {
        next_trigger(fw_peq.event());
    } else if(credit_received.trywait() >= 0) {
        auto payload = fw_peq.get();
        phase_type phase = tlm::nw::REQUEST;
        sc_core::sc_time t = sc_core::SC_ZERO_TIME;
        auto ret = nb_transport_fw(*payload, phase, t);
        sc_assert((ret == tlm::TLM_UPDATED && phase == tlm::nw::CONFIRM) || ret == tlm::TLM_COMPLETED);
        (void)ret;
        if(fw_peq.has_next())
            next_trigger(clk_i->read());
    } else {
        next_trigger(credit_received.get_post_event());
    }
}

tlm::tlm_sync_enum clip_initiator_b::nb_transport_bw(payload_type& trans, phase_type& phase, sc_core::sc_time& t) {
    if(trans.get_command() == clip_cmd::CREDIT) {
        credit_received.post();
        if(phase == tlm::nw::INDICATION)
            phase = tlm::nw::RESPONSE;
        t = clk_i.read() - 1_ps;
    }
    return tlm::TLM_COMPLETED;
}

void clip_initiator_b::snoop_resp(payload_type& payload, bool sync) { SCCFATAL(SCMOD) << "unexpected snoop_resp() call"; }

clip_target_b::clip_target_b(sc_core::sc_module_name const& nm, unsigned max_credits, unsigned phitwidth)
: sc_core::sc_module(nm)
, credit_avail("credit_avail", max_credits)
, phitwidth(phitwidth)
, handle_credit_return(max_credits > 0) {
    bw_i(*this);
    if(handle_credit_return) {
#if IEEE_1666_SYSTEMC < 202301L
        SC_HAS_PROCESS(clip_target_b);
#endif
        SC_METHOD(process_crd);
        sensitive << credit_avail.get_post_event();
        SC_METHOD(notify_crd);
        sensitive << crd_update.event();
        dont_initialize();
    }
}

unsigned clip_target_b::transport(payload_type& payload) {
    if(payload.get_command() == clip_cmd::CREDIT) {
        if(handle_credit_return) {
            SCCERR(SCMOD) << "unexpected CREDIT command received via transport() while handle_credit_return is true";
        } else {
            phase_type phase = tlm::nw::INDICATION;
            sc_core::sc_time t = sc_core::SC_ZERO_TIME;
            auto ret = nb_transport_bw(payload, phase, t);
            sc_assert((ret == tlm::TLM_UPDATED && phase == tlm::nw::RESPONSE) || ret == tlm::TLM_COMPLETED);
            (void)ret;
            return 1;
        }
    }
    return 0;
}

tlm::tlm_sync_enum clip_target_b::nb_transport_fw(payload_type& trans, phase_type& phase, sc_core::sc_time& t) {
    if(phase == tlm::nw::REQUEST) {
        if(handle_credit_return)
            crd_update.notify(1, clk_i.read());
        fw_o->transport(trans);
        phase = tlm::nw::CONFIRM;
        t = clk_i.read() - 1_ps;
    } else {
        SCCFATAL(SCMOD) << "unexpected phase " << phase;
    }
    return tlm::TLM_COMPLETED;
}
void clip_target_b::notify_crd() {
    auto val = crd_update.get_next();
    if(val.has_value()) {
        auto value = val.value();
        for(auto i = 0u; i < value; ++i)
            credit_avail.post();
    }
}

void clip_target_b::process_crd() {
    if(credit_avail.trywait() >= 0) {
        payload_type payload;
        payload.set_command(clip_cmd::CREDIT);
        phase_type phase = tlm::nw::INDICATION;
        sc_core::sc_time t = sc_core::SC_ZERO_TIME;
        auto ret = nb_transport_bw(payload, phase, t);
        sc_assert((ret == tlm::TLM_UPDATED && phase == tlm::nw::RESPONSE) || ret == tlm::TLM_COMPLETED);
        (void)ret;
        next_trigger(clk_i->read());
    } else {
        next_trigger(credit_avail.get_post_event());
    }
}

} // namespace clip
