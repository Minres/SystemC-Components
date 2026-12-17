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

template <unsigned WIDTH> clip_shared_ptr make_flit(unsigned index) {
    clip_shared_ptr payload = clip_mm::get().allocate();
    payload->set_command(clip_cmd::FLIT);
    auto& data = payload->get_data();
    data.resize(WIDTH / 8);
    for(unsigned i = 0; i < data.size(); ++i) {
        data[i] = static_cast<uint8_t>(index + i);
    }
    return payload;
}

template <unsigned WIDTH, unsigned CREDITS> void run_scenario(unsigned count) {
    CAPTURE(WIDTH, CREDITS, count);
    auto& dut = factory::get<testbench<WIDTH, CREDITS>>();
    dut.received.clear();
    dut.arrival_times.clear();
    // Submit off the clock boundary to exercise alignment as well as queuing.
    sc_core::sc_start(sc_core::sc_time(125, sc_core::SC_PS));
    std::vector<std::vector<uint8_t>> expected_data;
    for(unsigned i = 0; i < count; ++i) {
        auto payload = make_flit<WIDTH>(i);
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

template <unsigned WIDTH> void run_credits(unsigned count) {
    run_scenario<WIDTH, 1>(count);
    run_scenario<WIDTH, 4>(count);
    run_scenario<WIDTH, 15>(count);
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

namespace clip {
namespace {
struct recording_testbench : sc_core::sc_module {
    ::lwtr::tx_db* previous_db{::lwtr::tx_db::get_default_db()};
    ::lwtr::tx_db db{"clip_lwtr_test"};
    testbench<256, 1> dut{"dut", &db};

    recording_testbench()
    : recording_testbench(sc_core::sc_gen_unique_name("recording_testbench")) {}

    explicit recording_testbench(sc_core::sc_module_name name)
    : sc_module(name) {
        ::lwtr::tx_db::set_default_db(previous_db);
    }
};
factory::add<recording_testbench> recording_tb;

struct recording_capture {
    unsigned flits{0}, credits{0}, begins{0}, ends{0}, parents{0};
    uint64_t attributes, handles, relations;

    explicit recording_capture(::lwtr::tx_db const& db) {
        attributes = ::lwtr::tx_handle::register_record_attribute_cb(
            [this, &db](::lwtr::tx_handle const& h, char const* name, ::lwtr::value const& value) {
                if(h.get_tx_fiber().get_tx_db() == &db && name && std::string(name) == "trans") {
                    auto const& fields = nonstd::get<::lwtr::object>(value);
                    REQUIRE(fields.size() == 2);
                    REQUIRE(fields[0].first == "ptr");
                    REQUIRE(fields[1].first == "type");
                    auto const& type = nonstd::get<std::string>(fields[1].second);
                    flits += type == "FLIT";
                    credits += type == "CREDIT";
                }
            });
        handles = ::lwtr::tx_handle::register_class_cb(
            [this, &db](::lwtr::tx_handle const& h, ::lwtr::callback_reason reason, ::lwtr::value const&) {
                if(h.get_tx_fiber().get_tx_db() == &db) {
                    begins += reason == ::lwtr::BEGIN;
                    ends += reason == ::lwtr::END;
                }
            });
        relations = ::lwtr::tx_handle::register_relation_cb(
            [this, &db](::lwtr::tx_handle const& h, ::lwtr::tx_handle const&, ::lwtr::tx_relation_handle relation) {
                if(h.get_tx_fiber().get_tx_db() == &db)
                    parents += db.get_relation_name(relation) == "PARENT_CHILD";
            });
    }

    ~recording_capture() {
        ::lwtr::tx_handle::unregister_record_attribute_cb(attributes);
        ::lwtr::tx_handle::unregister_class_cb(handles);
        ::lwtr::tx_handle::unregister_relation_cb(relations);
    }
};
} // namespace

TEST_CASE("clip-lwtr-recording", "[CLIP][LWTR]") {
    auto& bench = factory::get<recording_testbench>();
    auto& dut = bench.dut;
    recording_capture recorded(bench.db);
    dut.received.clear();
    for(unsigned i = 0; i < 4; ++i) {
        auto payload = make_flit<256>(i);
        dut.tx.fw_i->transport(*payload);
    }
    sc_core::sc_start(16 * dut.clk.read());
    REQUIRE(dut.received.size() == 4);
    for(unsigned i = 0; i < 4; ++i) {
        REQUIRE(dut.received[i]->get_data() == make_flit<256>(i)->get_data());
        REQUIRE(dut.received[i]->get_extension<tlm::scc::lwtr::link_pred_ext>() == nullptr);
    }
    REQUIRE(recorded.flits == 12);
    REQUIRE(recorded.credits >= 12);
    REQUIRE(recorded.begins == recorded.ends);
    REQUIRE(recorded.parents >= 8);
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_ERROR) == 0);
    REQUIRE(sc_core::sc_report_handler::get_count(sc_core::SC_WARNING) == 0);
}

TEST_CASE("clip-lwtr-command-attributes", "[CLIP][LWTR]") {
    unsigned index = 0;
    for(auto const& command : {std::string("FLIT"), std::string("CREDIT"), std::string("CRDRTN")}) {
        clip_payload payload;
        payload.set_command(static_cast<clip_cmd>(index++));
        auto value = ::lwtr::record(payload);
        auto const& fields = nonstd::get<::lwtr::object>(value);
        REQUIRE(nonstd::get<uint64_t>(fields[0].second) == reinterpret_cast<uintptr_t>(&payload));
        REQUIRE(nonstd::get<std::string>(fields[1].second) == command);
    }
}
} // namespace clip
