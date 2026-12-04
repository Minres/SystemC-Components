#ifndef SCC_NU_ROUTER_UNIT_TESTBENCH_H
#define SCC_NU_ROUTER_UNIT_TESTBENCH_H

#include <router_test_helpers.h>
#include <scc/nu_router.h>

#include <algorithm>
#include <limits>

namespace nu_router_tests {
using router_test_helpers::ns;
using router_test_helpers::recording_initiator;
using router_test_helpers::recording_target;
using router_test_helpers::transaction;

struct testbench : sc_core::sc_module {
    static constexpr uint64_t high_base = std::numeric_limits<uint64_t>::max() - 255;
    sc_core::sc_signal<sc_core::sc_time> clock{"clock"};
    sc_core::sc_signal<sc_core::sc_time> slow_clock{"slow_clock"};
    recording_initiator<64> upstream0{"upstream0"};
    recording_initiator<256> upstream1{"upstream1"};
    scc::nu_router router{"router", 4, 2};
    recording_target<32> remapped{"remapped"};
    recording_target<64> absolute{"absolute"};
    recording_target<128> single{"single"};
    recording_target<64> high{"high"};

    testbench()
    : testbench(sc_core::sc_gen_unique_name("nu_router_testbench")) {}
    testbench(sc_core::sc_module_name name)
    : sc_module(name) {
        upstream0.socket.bind(router.target_socket<64>(0));
        upstream1.socket.bind(router.target_socket<256>(1));
        router.target_clock(0)(clock);
        router.target_clock(1)(slow_clock);
        router.bind(remapped.socket, 0, 0x1100, 0x100, true)(clock);
        router.bind(absolute.socket, 1, 0x2100, 0x100, false)(slow_clock);
        router.bind(single.socket, 2, 0x3100, 1, true)(clock);
        router.bind(high.socket, 3, high_base, 256, false)(clock);
        router.set_initiator_base(1, 0x1000);
        absolute.memory_base = absolute.dmi_start = 0x2100;
        absolute.dmi_end = 0x21ff;
        high.memory_base = high.dmi_start = high_base;
        high.dmi_end = std::numeric_limits<uint64_t>::max();
        router.clk_i(clock);
#if defined(NU_ROUTER_crossbar)
        router.set_at_architecture(scc::at_router::crossbar::create<>, 64);
#elif defined(NU_ROUTER_xbar_lat)
        router.set_at_architecture(scc::at_router::xbar_lat::create<>, 64);
#elif defined(NU_ROUTER_hub)
        router.set_at_architecture(scc::at_router::hub::create<>, 64);
#endif
    }

    void start_of_simulation() override {
        clock = ns(10);
        slow_clock = ns(20);
    }

    void start() { sc_core::sc_start(ns(100)); }
};

} // namespace nu_router_tests
#endif
