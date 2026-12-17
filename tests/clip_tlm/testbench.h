#ifndef CLIP_TESTBENCH_H
#define CLIP_TESTBENCH_H

#include <clip/lwtr/tlm_recorder_module.h>
#include <vector>

namespace clip {

template <unsigned WIDTH, unsigned CREDITS> struct testbench : sc_core::sc_module, tlm::scc::pe::intor_fw_nb_t<clip_payload> {
    sc_core::sc_signal<sc_core::sc_time> clk{"clk", sc_core::sc_time(1, sc_core::SC_NS)};
    clip_initiator<WIDTH> tx{"tx"};
    lwtr::clip_recorder_module<WIDTH> recorder;
    clip_target<WIDTH> rx{"rx", CREDITS};
    std::vector<clip_shared_ptr> received;
    std::vector<sc_core::sc_time> arrival_times;

    testbench()
    : testbench(sc_core::sc_gen_unique_name("testbench")) {}

    explicit testbench(sc_core::sc_module_name const& nm, ::lwtr::tx_db* db = ::lwtr::tx_db::get_default_db())
    : sc_module(nm)
    , recorder("recorder", true, db) {
        tx.sckt(recorder.ts);
        recorder.is(rx.sckt);
        tx.clk_i(clk);
        rx.clk_i(clk);
        rx.fw_o(*this);
    }

    void transport(clip_payload& payload, bool lt_transport = false) override {
        received.emplace_back(&payload);
        arrival_times.push_back(sc_core::sc_time_stamp());
    }

    void snoop_resp(clip_payload&, bool = false) override { SCCFATAL(SCMOD) << "unexpected snoop response"; }
};

} // namespace clip
#endif // CLIP_TESTBENCH_H
