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

#include <cci_configuration>
#include <cstdint>
#include <scc/cci_param_restricted.h>
#include <scc/peq.h>
#include <scc/report.h>
#include <scc/sc_variable.h>
#include <tlm/nw/tlm_network_gp.h>
#include <tlm/nw/tlm_network_sockets.h>
#include <tlm/scc/tlm_gp_shared.h>
#include <tlm/scc/tlm_mm.h>
#include <util/attributes.h>

//! @brief CXS TLM utilities
namespace cxs {
enum class CXS_CMD { FLIT, CREDIT, CRDRTN };

struct cxs_flit_payload : public tlm::nw::tlm_network_payload<CXS_CMD> {
    cxs_flit_payload() = default;

    explicit cxs_flit_payload(tlm::nw::tlm_base_mm_interface* mm)
    : tlm::nw::tlm_network_payload<CXS_CMD>(mm) {}

    std::array<uint8_t, 8> start_ptr;
    std::array<uint8_t, 8> end_ptr;
    uint8_t start{0};
    uint8_t end{0};
    uint8_t end_error{0};
    bool last{false};

    cxs_flit_payload& operator=(const cxs_flit_payload& x) {
        tlm::nw::tlm_network_payload<CXS_CMD>::operator=(x);
        start_ptr = x.start_ptr;
        end_ptr = x.end_ptr;
        end = x.end;
        end_error = x.end_error;
        last = x.last;
        return (*this);
    }
};

struct cxs_flit_types {
    using tlm_payload_type = cxs_flit_payload;
    using tlm_phase_type = ::tlm::tlm_phase;
};

enum class CXS_PKT { DATA };
struct cxs_packet_payload : public tlm::nw::tlm_network_payload<CXS_PKT> {
    cxs_packet_payload() = default;

    explicit cxs_packet_payload(tlm::nw::tlm_base_mm_interface* mm)
    : tlm::nw::tlm_network_payload<CXS_PKT>(mm) {}
};

struct cxs_packet_types {
    using tlm_payload_type = cxs_packet_payload;
    using tlm_phase_type = ::tlm::tlm_phase;
};

bool register_extensions();
extern bool registered;

} // namespace cxs

namespace tlm {
namespace scc {
// provide needed info for SCC memory manager
template <> struct tlm_mm_traits<cxs::cxs_flit_types> {
    using mm_if_type = tlm::nw::tlm_base_mm_interface;
    using payload_base = tlm::nw::tlm_network_payload_base;
};
template <> struct tlm_mm_traits<cxs::cxs_packet_types> {
    using mm_if_type = tlm::nw::tlm_base_mm_interface;
    using payload_base = tlm::nw::tlm_network_payload_base;
};
} // namespace scc
} // namespace tlm

namespace cxs {
template <unsigned PHITWIDTH = 256, int N = 1>
using cxs_flit_initiator_socket = tlm::nw::tlm_network_initiator_socket<PHITWIDTH, CXS_CMD, cxs_flit_types, N>;
template <unsigned PHITWIDTH = 256, int N = 1>
using cxs_flit_target_socket = tlm::nw::tlm_network_target_socket<PHITWIDTH, CXS_CMD, cxs_flit_types, N>;
using cxs_flit_shared_ptr = tlm::scc::tlm_payload_shared_ptr<cxs_flit_payload>;
using cxs_flit_mm = tlm::scc::tlm_mm<cxs_flit_types, false>;

template <int N = 1> using cxs_pkt_initiator_socket = tlm::nw::tlm_network_initiator_socket<8, CXS_PKT, cxs_packet_types, N>;
template <int N = 1> using cxs_pkt_target_socket = tlm::nw::tlm_network_target_socket<8, CXS_PKT, cxs_packet_types, N>;
using cxs_pkt_shared_ptr = tlm::scc::tlm_payload_shared_ptr<cxs_packet_payload>;
using cxs_pkt_mm = tlm::scc::tlm_mm<cxs_packet_types, false>;

struct cxs_packet_extension : public tlm::tlm_extension<cxs_packet_extension> {
    SCC_NODISCARD tlm_extension_base* clone() const override {
        auto ret = new cxs_packet_extension();
        *ret = *this;
        return ret;
    }
    void copy_from(tlm_extension_base const& ext) override { *this = dynamic_cast<cxs_packet_extension const&>(ext); }
    ~cxs_packet_extension() override = default;

    std::vector<cxs_pkt_shared_ptr> packets;
};

template <unsigned PHITWIDTH = 256, unsigned CXSMAXPKTPERFLIT = 2>
struct cxs_transmitter : public sc_core::sc_module,
                         public tlm::nw::tlm_network_fw_transport_if<cxs_packet_types>,
                         public tlm::nw::tlm_network_bw_transport_if<cxs_flit_types> {
    using flit_tx_type = cxs_flit_types::tlm_payload_type;
    using flit_phase_type = cxs_flit_types::tlm_phase_type;

    using pkt_tx_type = cxs_packet_types::tlm_payload_type;
    using pkt_phase_type = cxs_packet_types::tlm_phase_type;

    static constexpr unsigned PHIT_BYTE_WIDTH = PHITWIDTH / 8;
    static constexpr unsigned BUCKET_SIZE = PHITWIDTH / 8 / CXSMAXPKTPERFLIT;

    sc_core::sc_in<bool> clk_i{"clk_i"};

    sc_core::sc_in<bool> rst_i{"rst_i"};

    cxs_pkt_target_socket<> tsck{"tsck"};

    cxs_flit_initiator_socket<PHITWIDTH> isck{"isck"};

    cci::cci_param<sc_core::sc_time> clock_period{"clock_period", sc_core::SC_ZERO_TIME, "clock period of the CXS transmitter"};

    scc::cci_param_restricted<unsigned> burst_len{"burst_len", 1, scc::min_restriction(1u),
                                                  "minimum amount of credits to start transmitting flits, shall be larger than 0"};

    cxs_transmitter(sc_core::sc_module_name const& nm)
    : sc_core::sc_module(nm) {
        register_extensions();
        tsck(*this);
        isck(*this);
#if IEEE_1666_SYSTEMC < 202301L
        SC_HAS_PROCESS(cxs_transmitter);
#endif
        SC_METHOD(clock);
        sensitive << clk_i.pos();
        SC_METHOD(handle_received_credits);
        sensitive << received_credits.event();
        dont_initialize();
    }

private:
    void start_of_simulation() override {
        if(clock_period.get_value() == sc_core::SC_ZERO_TIME)
            if(auto clk_if = dynamic_cast<sc_core::sc_clock*>(clk_i.get_interface()))
                clock_period.set_value(clk_if->period());
    }

    void b_transport(pkt_tx_type& trans, sc_core::sc_time& t) override {
        flit_tx_type tx;
        auto ext = new cxs_packet_extension();
        tx.set_extension(ext);
        ext->packets.emplace_back(&trans);
        isck->b_transport(tx, t);
    }

    tlm::tlm_sync_enum nb_transport_fw(pkt_tx_type& trans, pkt_phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Forwarding CXS packet with size " << trans.get_data().size() << "bytes";
        if(phase == tlm::nw::REQUEST) {
            pkt_peq.notify(cxs_pkt_shared_ptr(&trans), t);
            if(clock_period.get_value() != sc_core::SC_ZERO_TIME)
                t += clock_period.get_value() - 1_ps;
            phase = tlm::nw::CONFIRM;
            return tlm::TLM_UPDATED;
        }
        throw std::runtime_error("illegal request in forward path");
    }

    unsigned int transport_dbg(pkt_tx_type& trans) override { return 0; }

    tlm::tlm_sync_enum nb_transport_bw(flit_tx_type& trans, flit_phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Received non-blocking transaction in bw path with phase " << phase.get_name() << " and command "
                           << static_cast<unsigned>(trans.get_command());
        if(phase == tlm::nw::REQUEST && trans.get_command() == cxs::CXS_CMD::CREDIT) {
            received_credits.notify(trans.get_data()[0], sc_core::SC_ZERO_TIME);
            SCCTRACE(SCMOD) << "Received " << static_cast<unsigned>(trans.get_data()[0]) << " credit(s), " << available_credits.get()
                            << " credit(s) in total";
            if(clock_period.get_value() > sc_core::SC_ZERO_TIME)
                t += clock_period - 1_ps;
            phase = tlm::nw::CONFIRM;
            return tlm::TLM_UPDATED;
        }
        throw std::runtime_error("illegal request in backward path");
    }

    void handle_received_credits() {
        while(received_credits.has_next()) {
            auto crd = received_credits.get();
            available_credits += crd;
        }
    }

    void clock() {
        if(rst_i.read()) {
            available_credits = 0u;
            pkt_peq.clear();
            pending_pkt = nullptr;
            return;
        }
        if((!pending_pkt && !pkt_peq.has_next()) ||                         // there are no packets to send
           (!burst_credits && (available_credits < burst_len.get_value()))) // we do not have enough credits to burst-send flits
            return;
        auto* ptr = cxs_flit_mm::get().allocate();
        auto ext = ptr->get_extension<cxs_packet_extension>();
        if(!ext) {
            ext = new cxs_packet_extension();
            ptr->set_auto_extension(ext);
        }
        auto next_bucket = 0U;
        auto start_ptr_idx = 0U;
        auto end_ptr_idx = 0U;
        while(pkt_peq.has_next() || pending_pkt) {
            auto trans = pending_pkt ? pending_pkt : pkt_peq.get();
            pending_pkt = nullptr;
            if(!transfered_pkt_bytes) { // we start a new packet
                ptr->start |= 1u << start_ptr_idx;
                ptr->start_ptr[start_ptr_idx++] = next_bucket;
            }
            const auto remaining_bytes = trans->get_data().size() - transfered_pkt_bytes;
            const auto remaining_buckets = (CXSMAXPKTPERFLIT - next_bucket);
            const auto bucketed_size = (remaining_bytes + BUCKET_SIZE - 1) / BUCKET_SIZE;
            if(bucketed_size > remaining_buckets) {
                // packet exceeds current flit, so sen the flit
                transfered_pkt_bytes += remaining_buckets * BUCKET_SIZE;
                pending_pkt = trans;
                break;
            } else {
                // packet fits into current flit length
                ptr->end |= 1u << end_ptr_idx;
                ptr->end_ptr[end_ptr_idx++] =
                    (static_cast<size_t>(next_bucket) * BUCKET_SIZE + remaining_bytes + 1) / 4 - 1; // end pointer is 4 byte aligned
                ptr->last = true;
                next_bucket += bucketed_size;
                ext->packets.push_back(trans);
                transfered_pkt_bytes = 0;
            }
        }
        sc_core::sc_time t;
        auto phase = tlm::nw::REQUEST;
        isck->nb_transport_fw(*ptr, phase, t);
        if(!burst_credits) {
            burst_credits = burst_len.get_value();
            available_credits -= burst_credits;
        }
        burst_credits--;
        SCCTRACE(SCMOD) << "Transmitted one flit, " << available_credits.get() << " credit(s) in total";
    }

    scc::peq<cxs_pkt_shared_ptr> pkt_peq;
    cxs_pkt_shared_ptr pending_pkt;
    unsigned transfered_pkt_bytes{0};

    scc::peq<unsigned> received_credits;
    scc::sc_variable<unsigned> available_credits{"available_credits", 0};
    unsigned burst_credits{0};
};

template <unsigned PHITWIDTH = 64, unsigned CXSMAXPKTPERFLIT = 2>
struct cxs_receiver : public sc_core::sc_module,
                      public tlm::nw::tlm_network_fw_transport_if<cxs_flit_types>,
                      public tlm::nw::tlm_network_bw_transport_if<cxs_packet_types> {
    using flit_tx_type = cxs_flit_types::tlm_payload_type;
    using flit_phase_type = cxs_flit_types::tlm_phase_type;

    using pkt_tx_type = cxs_packet_types::tlm_payload_type;
    using pkt_phase_type = cxs_packet_types::tlm_phase_type;

    static constexpr unsigned PHIT_BYTE_WIDTH = PHITWIDTH / 8;
    static constexpr unsigned BUCKET_SIZE = PHITWIDTH / 8 / CXSMAXPKTPERFLIT;

    sc_core::sc_in<bool> clk_i{"clk_i"};

    sc_core::sc_in<bool> rst_i{"rst_i"};

    cxs_flit_target_socket<PHITWIDTH> tsck{"tsck"};

    cxs_pkt_initiator_socket<> isck{"isck"};

    cci::cci_param<sc_core::sc_time> clock_period{"clock_period", sc_core::SC_ZERO_TIME, "clock period of the CXS receiver"};

    scc::cci_param_restricted<unsigned> max_credit{"max_credits", 1, scc::min_restriction(1u),
                                                   "CXS_MAX_CREDIT property, shall be larger than 0"};

    cxs_receiver(sc_core::sc_module_name const& nm)
    : sc_core::sc_module(nm) {
        register_extensions();
        tsck(*this);
        isck(*this);
#if IEEE_1666_SYSTEMC < 202301L
        SC_HAS_PROCESS(cxs_receiver);
#endif
        SC_METHOD(clock);
        sensitive << clk_i.pos();
        dont_initialize();
        SC_METHOD(handle_received_credits);
        sensitive << returned_credits.event();
        dont_initialize();
    }

private:
    void start_of_simulation() override {
        if(clock_period.get_value() == sc_core::SC_ZERO_TIME)
            if(auto clk_if = dynamic_cast<sc_core::sc_clock*>(clk_i.get_interface()))
                clock_period.set_value(clk_if->period());
    }

    void b_transport(flit_tx_type& trans, sc_core::sc_time& t) override {
        auto ext = trans.get_extension<cxs_packet_extension>();
        sc_assert(ext);
        auto tx = ext->packets.front();
        isck->b_transport(*tx, t);
    }

    tlm::tlm_sync_enum nb_transport_fw(flit_tx_type& trans, flit_phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Received non-blocking transaction in fw path with phase " << phase.get_name();
        returned_credits.notify(1, sc_core::SC_ZERO_TIME);
        if(trans.end) {
            auto ext = trans.get_extension<cxs::cxs_packet_extension>();
            for(auto& orig_ptr : ext->packets) {
                auto ph = tlm::nw::REQUEST;
                auto d = sc_core::SC_ZERO_TIME;
                SCCDEBUG(SCMOD) << "Forwarding CXS pkt with size " << orig_ptr->get_data().size() << "bytes";
                auto status = isck->nb_transport_fw(*orig_ptr, ph, t);
                sc_assert(status == tlm::TLM_UPDATED);
            }
        }
        if(clock_period.get_value() != sc_core::SC_ZERO_TIME)
            t += clock_period.get_value() - 1_ps;
        phase = tlm::nw::RESPONSE;
        return tlm::TLM_UPDATED;
    }

    unsigned int transport_dbg(flit_tx_type& trans) override { return 0; }

    tlm::tlm_sync_enum nb_transport_bw(pkt_tx_type& trans, flit_phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Received non-blocking transaction in bw path with phase " << phase.get_name();
        if(phase == tlm::nw::CONFIRM)
            return tlm::TLM_ACCEPTED;
        throw std::runtime_error("illegal request in backward path");
    }

    void handle_received_credits() {
        while(returned_credits.has_next()) {
            auto crd = returned_credits.get();
            available_credits += crd;
        }
    }

    void clock() {
        if(rst_i.read()) {
            available_credits = max_credit.get_value();
        } else if(available_credits > 0u) {
            auto* ptr = cxs_flit_mm::get().allocate();
            ptr->set_command(cxs::CXS_CMD::CREDIT);
            ptr->set_data({1});
            auto ph = tlm::nw::REQUEST;
            auto t = sc_core::SC_ZERO_TIME;
            auto status = tsck->nb_transport_bw(*ptr, ph, t);
            sc_assert(status == tlm::TLM_UPDATED);
            available_credits -= 1u;
        }
    }
    scc::sc_variable<unsigned> available_credits{"available_credits", 0};
    scc::peq<unsigned> returned_credits;
};

template <unsigned PHITWIDTH = 64>
struct cxs_channel : public sc_core::sc_module,
                     public tlm::nw::tlm_network_fw_transport_if<cxs_flit_types>,
                     public tlm::nw::tlm_network_bw_transport_if<cxs_flit_types> {

    using transaction_type = cxs_flit_types::tlm_payload_type;
    using phase_type = cxs_flit_types::tlm_phase_type;

    sc_core::sc_in<bool> rx_clk_i{"rx_clk_i"};

    cxs_flit_target_socket<PHITWIDTH> tsck{"tsck"};

    sc_core::sc_in<bool> tx_clk_i{"tx_clk_i"};

    cxs_flit_initiator_socket<PHITWIDTH> isck{"isck"};

    cci::cci_param<sc_core::sc_time> channel_delay{"channel_delay", sc_core::SC_ZERO_TIME, "delay of the CXS channel"};

    cci::cci_param<sc_core::sc_time> tx_clock_period{"tx_clock_period", sc_core::SC_ZERO_TIME,
                                                     "transmitter side clock period of the CXS channel"};

    cci::cci_param<sc_core::sc_time> rx_clock_period{"rx_clock_period", sc_core::SC_ZERO_TIME,
                                                     "receiver side clock period of the CXS channel"};

    cxs_channel(sc_core::sc_module_name const& nm)
    : sc_core::sc_module(nm) {
        isck(*this);
        tsck(*this);
#if IEEE_1666_SYSTEMC < 202301L
        SC_HAS_PROCESS(cxs_channel);
#endif
        SC_METHOD(fw);
        SC_METHOD(bw);
    }

    void b_transport(transaction_type& trans, sc_core::sc_time& t) override {
        t += channel_delay;
        isck->b_transport(trans, t);
    }

    tlm::tlm_sync_enum nb_transport_fw(transaction_type& trans, phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Received non-blocking transaction in fw path with phase " << phase.get_name();
        if(phase == tlm::nw::REQUEST) {
            if(trans.get_data().size() > PHITWIDTH / 8) {
                SCCERR(SCMOD) << "A CXS flit can be maximal " << PHITWIDTH / 8 << " bytes long, current data length is "
                              << trans.get_data().size() << " bytes";
            }
            if(tx_clock_period.get_value().value()) {
                auto exit_cycle =
                    (sc_core::sc_time_stamp().value() + channel_delay.get_value().value()) / tx_clock_period.get_value().value() + 1;
                fw_peq.notify(cxs_flit_shared_ptr(&trans),
                              scc::cycles_to_time(tx_clock_period.get_value(), exit_cycle) - sc_core::sc_time_stamp());
            } else
                fw_peq.notify(cxs_flit_shared_ptr(&trans), channel_delay.get_value());
            if(rx_clock_period.get_value() > sc_core::SC_ZERO_TIME)
                t += rx_clock_period - 1_ps;
            phase = tlm::nw::CONFIRM;
            return tlm::TLM_UPDATED;
        } else if(phase == tlm::nw::RESPONSE) { // a credit response
            bw_resp.notify(sc_core::SC_ZERO_TIME);
            return tlm::TLM_ACCEPTED;
        }
        throw std::runtime_error("illegal request in forward path");
    }

    tlm::tlm_sync_enum nb_transport_bw(transaction_type& trans, phase_type& phase, sc_core::sc_time& t) override {
        SCCTRACEALL(SCMOD) << "Received non-blocking transaction in bw path with phase " << phase.get_name();
        if(phase == tlm::nw::REQUEST) { // this is a credit
            SCCTRACE(SCMOD) << "Forwarding " << static_cast<unsigned>(trans.get_data()[0]) << " credit(s)";
            if(rx_clock_period.get_value().value()) {
                auto exit_cycle =
                    (sc_core::sc_time_stamp().value() + channel_delay.get_value().value()) / rx_clock_period.get_value().value() + 1;
                bw_peq.notify(cxs_flit_shared_ptr(&trans),
                              scc::cycles_to_time(rx_clock_period.get_value(), exit_cycle) - sc_core::sc_time_stamp());
            } else
                bw_peq.notify(cxs_flit_shared_ptr(&trans), channel_delay.get_value());
            if(tx_clock_period.get_value() > sc_core::SC_ZERO_TIME)
                t += tx_clock_period - 1_ps;
            phase = tlm::nw::CONFIRM;
            return tlm::TLM_UPDATED;
        } else if(phase == tlm::nw::RESPONSE) { // a data transfer completion
            fw_resp.notify(sc_core::SC_ZERO_TIME);
            return tlm::TLM_ACCEPTED;
        }
        throw std::runtime_error("illegal response in backward path");
    }

    unsigned int transport_dbg(transaction_type& trans) override { return isck->transport_dbg(trans); }

private:
    void start_of_simulation() override {
        if(tx_clock_period.get_value() == sc_core::SC_ZERO_TIME)
            if(auto clk_if = dynamic_cast<sc_core::sc_clock*>(tx_clk_i.get_interface()))
                tx_clock_period.set_value(clk_if->period());
        if(rx_clock_period.get_value() == sc_core::SC_ZERO_TIME)
            if(auto clk_if = dynamic_cast<sc_core::sc_clock*>(rx_clk_i.get_interface()))
                rx_clock_period.set_value(clk_if->period());
    }

    void fw() {
        if(fw_resp.triggered() && tx_clock_period.get_value().value()) {
            auto next_cycle = sc_core::sc_time_stamp().value() / tx_clock_period.get_value().value() + 1;
            next_trigger(scc::cycles_to_time(tx_clock_period.get_value(), next_cycle) - sc_core::sc_time_stamp());
            return;
        }
        while(fw_peq.has_next()) {
            auto ptr = fw_peq.get();
            auto phase = tlm::nw::INDICATION;
            auto t = sc_core::SC_ZERO_TIME;
            auto sync = isck->nb_transport_fw(*ptr, phase, t);
            if(sync == tlm::TLM_ACCEPTED) {
                next_trigger(fw_resp);
                return;
            } else {
                sc_assert(sync == tlm::TLM_UPDATED || sync == tlm::TLM_COMPLETED);
                next_trigger(tx_clock_period.get_value());
                return;
            }
        }
        next_trigger(fw_peq.event());
    }

    void bw() {
        if(bw_resp.triggered() && rx_clock_period.get_value().value()) {
            auto next_cycle = sc_core::sc_time_stamp().value() / rx_clock_period.get_value().value() + 1;
            next_trigger(scc::cycles_to_time(rx_clock_period.get_value(), next_cycle) - sc_core::sc_time_stamp());
            return;
        }
        while(bw_peq.has_next()) {
            auto ptr = bw_peq.get();
            auto ph{tlm::nw::REQUEST};
            sc_core::sc_time d;
            auto sync = tsck->nb_transport_bw(*ptr, ph, d);
            if(sync == tlm::TLM_ACCEPTED) {
                next_trigger(bw_resp);
                return;
            } else {
                sc_assert(sync == tlm::TLM_UPDATED || sync == tlm::TLM_COMPLETED);
                next_trigger(rx_clock_period.get_value());
                return;
            }
        }
        next_trigger(bw_peq.event());
    }

    scc::peq<cxs_flit_shared_ptr> fw_peq;
    scc::peq<cxs_flit_shared_ptr> bw_peq;
    sc_core::sc_event fw_resp, bw_resp;
};

} // namespace cxs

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

void record(SCVNS scv_tr_handle& handle, cxs::cxs_flit_payload const& o);
}
} // namespace nw
} // namespace tlm
#endif // CXS_CXS_TLM_H
