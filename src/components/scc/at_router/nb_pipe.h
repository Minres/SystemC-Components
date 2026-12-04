/*******************************************************************************
 * Copyright 2026 MINRES Technologies GmbH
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

#ifndef _SYSC_NB_ROUTER_NB_PIPE_H_
#define _SYSC_NB_ROUTER_NB_PIPE_H_

#include "cci/cfg/cci_param_typed.h"
#include "types.h"
#include <scc/peq.h>
#include <scc/report.h>
#include <scc/router_types.h>
#include <sysc/kernel/sc_simcontext.h>
#include <sysc/kernel/sc_wait.h>
#include <tlm/scc/tlm_gp_shared.h>
#include <tlm>
#include <util/range_lut.h>

namespace scc {
namespace at_router {
template <typename TYPES = tlm::tlm_base_protocol_types>
struct nb_pipe : public tlm::tlm_fw_nonblocking_transport_if<typename TYPES::tlm_payload_type, typename TYPES::tlm_phase_type>,
                 public tlm::tlm_bw_nonblocking_transport_if<typename TYPES::tlm_payload_type, typename TYPES::tlm_phase_type> {
    using this_class = nb_pipe<TYPES>;
    using tlm_generic_payload = typename TYPES::tlm_payload_type;
    using tlm_phase = typename TYPES::tlm_phase_type;

    sc_core::sc_signal_in_if<sc_core::sc_time>* clk_if{nullptr};

    t_port<TYPES> tport;

    i_port<TYPES> iport;

    cci::cci_param<unsigned> fw_latency;

    cci::cci_param<unsigned> bw_latency;

    nb_pipe(char const* name, unsigned bus_width)
    : tport((std::string(name) + "_tport").c_str())
    , iport((std::string(name) + "_iport").c_str())
    , fw_latency{(std::string(name) + "_fw_latency").c_str(), 0, "Latency of forward path in clock cycles"}
    , bw_latency{(std::string(name) + "_bw_latency").c_str(), 0, "Latency of backward path in clock cycles"}
    , tport_buswidth(bus_width)
    , iport_buswidth(bus_width)
    , name(name) {
        sc_core::sc_spawn_options opts;
        opts.spawn_method();
        sc_core::sc_spawn([this]() { fw(); }, nullptr, &opts);
        sc_core::sc_spawn([this]() { bw(); }, nullptr, &opts);
        tport.fw.bind(*this);
        iport.bw.bind(*this);
        iport.set_width = [this](unsigned width) { this->iport_buswidth = width; };
        tport.set_width = [this](unsigned width) { this->tport_buswidth = width; };
    }

    sc_core::sc_time const& get_target_clk_period() {
        return tport.clk.get_interface() ? tport.clk->read() : (clk_if ? clk_if->read() : sc_core::SC_ZERO_TIME);
    }

    sc_core::sc_time const& get_intor_clk_period() {
        return iport.clk.get_interface() ? iport.clk->read() : (clk_if ? clk_if->read() : sc_core::SC_ZERO_TIME);
    }

    bool adjust_to_clock_edge(sc_core::sc_time& t, sc_core::sc_time& clk_period) {
        if(clk_period.value()) {
            auto offset = t % clk_period;
            if(offset.value()) {
                t += clk_period - offset; // align to next clock edge
                return true;
            }
        }
        return false;
    }

    bool adjust_to_target_clock_edge(sc_core::sc_time& t) {
        auto clk_period = get_target_clk_period();
        return adjust_to_clock_edge(t, clk_period);
    }

    bool adjust_to_intor_clock_edge(sc_core::sc_time& t) {
        auto clk_period = get_intor_clk_period();
        return adjust_to_clock_edge(t, clk_period);
    }

    tlm::tlm_sync_enum nb_transport_fw(tlm_generic_payload& trans, tlm_phase& phase, sc_core::sc_time& t) override {
        adjust_to_intor_clock_edge(t);
        if(phase == tlm::BEGIN_REQ) {
            fw_que.notify(tlm::scc::tlm_gp_shared_ptr(&trans), t + get_target_clk_period() * fw_latency);
            phase = tlm::END_REQ;
            auto cycles = trans.is_write() ? (trans.get_data_length() * 8 + tport_buswidth - 1) / tport_buswidth : 1;
            t += (cycles * get_intor_clk_period()) - 1_ps;
            return tlm::TLM_UPDATED;
        }
        if(phase == tlm::END_RESP) {
            bw_retrigger.notify(t);
            return tlm::TLM_COMPLETED;
        }
        return tlm::TLM_ACCEPTED;
    }

    tlm::tlm_sync_enum nb_transport_bw(tlm_generic_payload& trans, tlm_phase& phase, sc_core::sc_time& t) override {
        adjust_to_target_clock_edge(t);
        if(phase == tlm::BEGIN_RESP) {
            SCCTRACE(name) << "Received BW trans 0x" << std::hex << &trans;
            bw_que.notify(tlm::scc::tlm_gp_shared_ptr(&trans), t + get_intor_clk_period() * bw_latency);
            phase = tlm::END_RESP;
            auto cycles = trans.is_read() ? (trans.get_data_length() * 8 + iport_buswidth - 1) / iport_buswidth : 1;
            t += (cycles * get_target_clk_period()) - 1_ps;
            return tlm::TLM_UPDATED;
        } else if(phase == tlm::END_REQ) {
            return tlm::TLM_ACCEPTED;
        } else {
            SCCFATAL("nb_arbitter") << __FUNCTION__ << ": illegal phase received: " << phase.get_name();
        }
        return tlm::TLM_COMPLETED;
    }

    void fw() {
        if(fw_que.has_next()) {
            auto trans = fw_que.get();
            SCCTRACE(name) << "Executing BW trans 0x" << std::hex << trans.get();
            tlm_phase phase = tlm::BEGIN_REQ;
            sc_core::sc_time t;
            auto res = iport.fw->nb_transport_fw(*trans, phase, t);
            if((res == tlm::TLM_UPDATED && phase == tlm::END_REQ) || res == tlm::TLM_COMPLETED) {
                adjust_to_intor_clock_edge(t);
                sc_core::next_trigger(t);
                SCCTRACEALL(name) << "next_trigger @+" << t;
                return;
            }
            SCCTRACEALL(name) << "next_trigger with retrigger";
            sc_core::next_trigger(fw_retrigger);
            return;
        }
        SCCTRACEALL(name) << "next_trigger with que trigger";
        sc_core::next_trigger(fw_que.event());
    }

    void bw() {
        if(bw_que.has_next()) {
            auto trans = bw_que.get();
            SCCTRACE(name) << "Executing BW trans 0x" << std::hex << trans.get();
            tlm_phase phase = tlm::BEGIN_RESP;
            sc_core::sc_time t;
            auto res = tport.bw->nb_transport_bw(*trans, phase, t);
            if((res == tlm::TLM_UPDATED && phase == tlm::END_RESP) || res == tlm::TLM_COMPLETED) {
                adjust_to_target_clock_edge(t);
                sc_core::next_trigger(t);
                SCCTRACEALL(name) << "next_trigger @+" << t;
                return;
            }
            SCCTRACEALL(name) << "next_trigger with retrigger";
            sc_core::next_trigger(bw_retrigger);
            return;
        }
        SCCTRACEALL(name) << "next_trigger with que trigger";
        sc_core::next_trigger(bw_que.event());
    }

private:
    unsigned tport_buswidth;
    unsigned iport_buswidth;
    using que_entry = tlm::scc::tlm_gp_shared_ptr;
    scc::peq<que_entry> fw_que;
    scc::peq<que_entry> bw_que;
    sc_core::sc_event fw_retrigger;
    sc_core::sc_event bw_retrigger;
    const std::string name;
};
} // namespace at_router
} // namespace scc
#endif
