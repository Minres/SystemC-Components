#include "testbench.h"
#include <factory.h>
#undef CHECK
#include <catch2/catch_all.hpp>

namespace clip {

factory::add<testbench<256, 1>> tb256_1;
factory::add<testbench<256, 4>> tb256_4;
factory::add<testbench<256, 15>> tb256_15;
factory::add<testbench<512, 1>> tb512_1;
factory::add<testbench<512, 4>> tb512_4;
factory::add<testbench<512, 15>> tb512_15;
factory::add<testbench<1024, 1>> tb1024_1;
factory::add<testbench<1024, 4>> tb1024_4;
factory::add<testbench<1024, 15>> tb1024_15;
factory::add<testbench<256, 0>> tb_manual;

template <unsigned Width> clip_shared_ptr make_flit(unsigned index) {
    clip_shared_ptr payload = clip_mm::get().allocate();
    payload->set_command(clip_cmd::FLIT);
    auto& data = payload->get_data();
    data.resize(Width / 8);
    for(unsigned i = 0; i < data.size(); ++i) {
        data[i] = static_cast<uint8_t>(index + i);
    }
    return payload;
}

template <unsigned Width, unsigned Credits> void run_scenario(unsigned count) {
    CAPTURE(Width, Credits, count);
    auto& dut = factory::get<testbench<Width, Credits>>();
    dut.received.clear();
    dut.arrival_times.clear();
    // Submit off the clock boundary to exercise alignment as well as queuing.
    sc_core::sc_start(sc_core::sc_time(125, sc_core::SC_PS));
    std::vector<std::vector<uint8_t>> expected_data;
    for(unsigned i = 0; i < count; ++i) {
        auto payload = make_flit<Width>(i);
        expected_data.push_back(payload->get_data());
        dut.tx.fw_i->transport(*payload);
        if(count == 1) {
            REQUIRE(dut.received.empty());
        }
    }
    // The PEQ must keep queued payloads alive after the caller releases ownership.
    for(unsigned cycles = 0; cycles < 256 && dut.received.size() < count; ++cycles) {
        sc_core::sc_start(dut.clk.read());
    }
    REQUIRE(dut.received.size() == count);
    for(unsigned i = 0; i < count; ++i) {
        REQUIRE(dut.received[i]->get_command() == clip_cmd::FLIT);
        REQUIRE(dut.received[i]->get_data() == expected_data[i]);
        REQUIRE(dut.arrival_times[i] % dut.clk.read() == sc_core::SC_ZERO_TIME);
        if(i > 0) {
            REQUIRE(dut.arrival_times[i] - dut.arrival_times[i - 1] >= dut.clk.read());
        }
    }
    sc_core::sc_start(16 * dut.clk.read());
    REQUIRE(dut.received.size() == count);
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_ERROR) == 0);
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_WARNING) == 0);
}

template <unsigned Width> void run_credits(unsigned count) {
    run_scenario<Width, 1>(count);
    run_scenario<Width, 4>(count);
    run_scenario<Width, 15>(count);
}

TEST_CASE("clip-single-flit", "[CLIP][tlm-level]") {
    run_credits<256>(1);
    run_credits<512>(1);
    run_credits<1024>(1);
}

TEST_CASE("clip-multi-flit", "[CLIP][tlm-level]") {
    // Exceed every initial credit limit to require credit recycling.
    run_credits<256>(32);
    run_credits<512>(32);
    run_credits<1024>(32);
}

TEST_CASE("clip-waits-for-credit", "[CLIP][tlm-level]") {
    auto& dut = factory::get<testbench<256, 0>>();
    dut.received.clear();
    dut.arrival_times.clear();
    for(unsigned i = 0; i < 2; ++i) {
        auto payload = make_flit<256>(i);
        dut.tx.fw_i->transport(*payload);
    }
    sc_core::sc_start(4 * dut.clk.read());
    REQUIRE(dut.received.empty());

    clip_payload credit;
    credit.set_command(clip_cmd::CREDIT);
    for(unsigned i = 0; i < 2; ++i) {
        REQUIRE(dut.rx.bw_i->transport(credit) == 1);
        sc_core::sc_start(4 * dut.clk.read());
        REQUIRE(dut.received.size() == i + 1);
        REQUIRE(dut.received[i]->get_data() == make_flit<256>(i)->get_data());
    }
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_ERROR) == 0);
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_WARNING) == 0);
}

} // namespace clip
