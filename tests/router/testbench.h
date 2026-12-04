#ifndef SCC_ROUTER_UNIT_TESTBENCH_H
#define SCC_ROUTER_UNIT_TESTBENCH_H

#include <router_test_helpers.h>
#include <scc/router.h>

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace router_tests {
using router_test_helpers::ns;
using router_test_helpers::recording_initiator;
using router_test_helpers::recording_target;
using router_test_helpers::transaction;

constexpr unsigned bus_width = ROUTER_TEST_WIDTH;
using router_type = scc::router<bus_width>;

struct testbench : sc_core::sc_module {
    static constexpr uint64_t high_base = std::numeric_limits<uint64_t>::max() - 255;
    sc_core::sc_signal<sc_core::sc_time> clock{"clock"};
    recording_initiator<bus_width> upstream0{"upstream0"};
    recording_initiator<bus_width> upstream1{"upstream1"};
    router_type router{"router", 4, 2};
    recording_target<bus_width> remapped{"remapped"};
    recording_target<bus_width> absolute{"absolute"};
    recording_target<bus_width> single{"single"};
    recording_target<bus_width> high{"high"};

    testbench()
    : testbench(sc_core::sc_gen_unique_name("router_testbench")) {}
    testbench(sc_core::sc_module_name name)
    : sc_module(name) {
        upstream0.socket.bind(router.target[0]);
        upstream1.socket.bind(router.target[1]);
        router.bind_target(remapped.socket, 0, "remapped");
        router.add_target_range("remapped", 0x1100, 0x100, true);
        router.bind_target(absolute.socket, 1, "absolute");
        router.add_target_range("absolute", 0x2100, 0x100, false);
        router.bind_target(single.socket, 2, 0x3100, 1, true);
        router.bind_target(high.socket, 3, high_base, 256, false);
        router.set_initiator_base(1, 0x1000);
        absolute.memory_base = absolute.dmi_start = 0x2100;
        absolute.dmi_end = 0x21ff;
        high.memory_base = high.dmi_start = high_base;
        high.dmi_end = std::numeric_limits<uint64_t>::max();
        router.clk_i(clock);
#if defined(ROUTER_crossbar)
        router.set_at_architecture(scc::at_router::crossbar::create<>);
#elif defined(ROUTER_xbar_lat)
        router.set_at_architecture(scc::at_router::xbar_lat::create<>);
#elif defined(ROUTER_hub)
        router.set_at_architecture(scc::at_router::hub::create<>);
#endif
    }

    void start_of_simulation() override { clock = ns(10); }
    void start() { sc_core::sc_start(ns(100)); }

    // Run blocking calls in a SystemC process so sc_mutex has a valid owner.
    void blocking(recording_initiator<bus_width>& upstream, tlm::tlm_generic_payload& gp, sc_core::sc_time& delay) {
        const auto process = sc_core::sc_spawn([&]() { upstream.socket->b_transport(gp, delay); });
        sc_core::sc_start(ns(1000), sc_core::SC_EXIT_ON_STARVATION);
        if(!process.terminated())
            throw std::runtime_error("blocking transport exceeded its simulation budget");
    }
};

} // namespace router_tests
#endif
