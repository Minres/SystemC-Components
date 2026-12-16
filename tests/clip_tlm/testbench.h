#ifndef CLIP_TESTBENCH_H
#define CLIP_TESTBENCH_H

#include <clip/clip_tlm.h>
#include <vector>

namespace clip {

template <unsigned WIDTH, unsigned CREDITS> struct testbench : sc_core::sc_module, tlm::scc::pe::intor_fw_nb_t<clip_payload> {
    sc_core::sc_signal<sc_core::sc_time> clk{"clk", sc_core::sc_time(1, sc_core::SC_NS)};
    clip_initiator<WIDTH> tx{"tx"};
    clip_target<WIDTH> rx{"rx", CREDITS};
    std::vector<clip_shared_ptr> received;
    std::vector<sc_core::sc_time> arrival_times;

    testbench()
    : testbench(sc_core::sc_gen_unique_name("testbench")) {}

    explicit testbench(sc_core::sc_module_name const& nm)
    : sc_module(nm) {
        tx.sckt(rx.sckt);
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
