#include "testbench.h"
#include <factory.h>
#undef CHECK
#include <catch2/catch_test_macros.hpp>

namespace router_tests {
factory::add<testbench> registration;

struct request_result {
    tlm::tlm_sync_enum status;
    tlm::tlm_phase phase;
    sc_core::sc_time delay;
};

template <unsigned WIDTH> request_result send(recording_initiator<WIDTH>& initiator, transaction& tx) {
    tlm::tlm_phase phase = tlm::BEGIN_REQ;
    auto delay = sc_core::SC_ZERO_TIME;
    const auto status = initiator.socket->nb_transport_fw(tx.gp, phase, delay);
    return {status, phase, delay};
}

// Every run has a finite simulation budget; CTest also has a wall-clock timeout.
static void drain() { sc_core::sc_start(ns(1000)); }

TEST_CASE("AT routes reads and writes without initiator offsets", "[router][at]") {
    auto& tb = factory::get<testbench>();
    tb.router.set_initiator_base(1, 0);
    tb.start();
    transaction write(0x1120, tlm::TLM_WRITE_COMMAND, 16);
    auto request = send(tb.upstream1, write);
    drain();
    REQUIRE(request.status == tlm::TLM_UPDATED);
    REQUIRE(request.phase == tlm::END_REQ);
    REQUIRE(write.gp.is_response_ok());
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x20);
    REQUIRE(tb.remapped.requests.front().payload == &write.gp);
    REQUIRE(tb.remapped.requests.front().marker == &write.marker);
    REQUIRE(tb.upstream0.responses.empty());
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.front().payload == &write.gp);
    REQUIRE(write.gp.get_ref_count() == 1);

    transaction read(0x1120, tlm::TLM_READ_COMMAND, 16);
    read.data.fill(0);
    send(tb.upstream0, read);
    drain();
    REQUIRE(read.gp.is_response_ok());
    REQUIRE(read.data == write.data);
    REQUIRE(tb.upstream0.responses.size() == 1);
    REQUIRE(tb.upstream0.responses.front().payload == &read.gp);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.remapped.requests.size() == 2);
    REQUIRE(read.gp.get_ref_count() == 1);
}

TEST_CASE("AT translates initiator bases before routing reads and writes", "[router][at]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction write(0x120, tlm::TLM_WRITE_COMMAND, 16);
    auto request = send(tb.upstream1, write);
    drain();
    REQUIRE(request.status == tlm::TLM_UPDATED);
    REQUIRE(request.phase == tlm::END_REQ);
    REQUIRE(write.gp.is_response_ok());
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x20);
    REQUIRE(tb.remapped.requests.front().payload == &write.gp);
    REQUIRE(tb.remapped.requests.front().marker == &write.marker);
    REQUIRE(tb.upstream0.responses.empty());
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.front().payload == &write.gp);
    REQUIRE(write.gp.get_ref_count() == 1);

    transaction read(0x1120, tlm::TLM_READ_COMMAND, 16);
    read.data.fill(0);
    send(tb.upstream0, read);
    drain();
    REQUIRE(read.gp.is_response_ok());
    REQUIRE(read.data == write.data);
    REQUIRE(tb.upstream0.responses.size() == 1);
    REQUIRE(tb.upstream0.responses.front().payload == &read.gp);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.remapped.requests.size() == 2);
    REQUIRE(read.gp.get_ref_count() == 1);
}

TEST_CASE("AT explicit END_RESP releases a stalled response path", "[router][at]") {
    auto& tb = factory::get<testbench>();
    tb.upstream1.explicit_end_response = true;
    tb.remapped.async_response = true;
    tb.router.set_initiator_base(1, 0);
    tb.start();
    transaction tx(0x1120);
    send(tb.upstream1, tx);
    drain();
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x20);
    REQUIRE(tb.remapped.responses_sent == 1);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.front().payload == &tx.gp);
    REQUIRE(tx.gp.is_response_ok());
    const auto response_address = tx.gp.get_address();

    tlm::tlm_phase phase = tlm::END_RESP;
    auto delay = ns(20);
    const auto status = tb.upstream1.socket->nb_transport_fw(tx.gp, phase, delay);
    drain();
    REQUIRE(status == tlm::TLM_COMPLETED);
    REQUIRE(tx.gp.get_address() == response_address);
    REQUIRE(tb.remapped.requests.size() == 1);

    // Completing a response must also unblock the next transaction on this ingress.
    tb.upstream1.explicit_end_response = false;
    transaction next(0x1140);
    send(tb.upstream1, next);
    drain();
    REQUIRE(next.gp.is_response_ok());
    REQUIRE(tb.upstream1.responses.size() == 2);
    REQUIRE(tb.upstream1.responses.back().payload == &next.gp);
    REQUIRE(tb.remapped.requests.size() == 2);
    REQUIRE(tb.remapped.requests.back().address == 0x40);
    REQUIRE(tx.gp.get_ref_count() == 1);
    REQUIRE(next.gp.get_ref_count() == 1);
}

TEST_CASE("AT explicit END_RESP does not add the initiator base again", "[router][at][regression]") {
    auto& tb = factory::get<testbench>();
    tb.upstream1.explicit_end_response = true;
    tb.remapped.async_response = true;
    tb.start();
    transaction tx(0x120);
    send(tb.upstream1, tx);
    drain();
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x20);
    REQUIRE(tb.remapped.responses_sent == 1);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.front().payload == &tx.gp);
    REQUIRE(tx.gp.is_response_ok());
    const auto response_address = tx.gp.get_address();

    tlm::tlm_phase phase = tlm::END_RESP;
    auto delay = ns(20);
    const auto status = tb.upstream1.socket->nb_transport_fw(tx.gp, phase, delay);
    drain();
    REQUIRE(status == tlm::TLM_COMPLETED);
    REQUIRE(tx.gp.get_address() == response_address);
    REQUIRE(tb.remapped.requests.size() == 1);

    // Completing a response must also unblock the next transaction on this ingress.
    tb.upstream1.explicit_end_response = false;
    transaction next(0x140);
    send(tb.upstream1, next);
    drain();
    REQUIRE(next.gp.is_response_ok());
    REQUIRE(tb.upstream1.responses.size() == 2);
    REQUIRE(tb.upstream1.responses.back().payload == &next.gp);
    REQUIRE(tb.remapped.requests.size() == 2);
    REQUIRE(tb.remapped.requests.back().address == 0x40);
    REQUIRE(tx.gp.get_ref_count() == 1);
    REQUIRE(next.gp.get_ref_count() == 1);
}

TEST_CASE("AT unmapped requests complete with an address error", "[router][at]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction tx(0x4000);
    const auto request = send(tb.upstream1, tx);
    drain();
    // Crossbars decode immediately; the hub arbitrates before decoding, so its
    // address error arrives through the backward response path.
    REQUIRE((request.status == tlm::TLM_COMPLETED || request.status == tlm::TLM_UPDATED));
    REQUIRE(tx.gp.get_response_status() == tlm::TLM_ADDRESS_ERROR_RESPONSE);
    REQUIRE(tb.remapped.requests.empty());
    REQUIRE(tb.absolute.requests.empty());
    REQUIRE(tb.single.requests.empty());
    REQUIRE(tb.high.requests.empty());
    REQUIRE(tb.upstream0.responses.empty());
    if(request.status == tlm::TLM_COMPLETED) {
        REQUIRE(tb.upstream1.responses.empty());
    } else {
        REQUIRE(request.phase == tlm::END_REQ);
        REQUIRE(tb.upstream1.responses.size() == 1);
        REQUIRE(tb.upstream1.responses.front().payload == &tx.gp);
    }
    REQUIRE(tx.gp.get_ref_count() == 1);
}

TEST_CASE("AT fallback preserves the effective address and returns target errors", "[router][at][default]") {
    auto& tb = factory::get<testbench>();
    tb.router.set_default_target(0);
    tb.remapped.response = tlm::TLM_COMMAND_ERROR_RESPONSE;
    tb.start();
    transaction tx(0x4000);
    send(tb.upstream1, tx);
    drain();
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x5000);
    REQUIRE(tx.gp.get_response_status() == tlm::TLM_COMMAND_ERROR_RESPONSE);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.front().payload == &tx.gp);
    REQUIRE(tb.upstream0.responses.empty());
}

TEST_CASE("AT concurrent initiators retain data and response ownership at one target", "[router][at][concurrency]") {
    auto& tb = factory::get<testbench>();
    tb.remapped.async_response = true;
    tb.router.set_initiator_base(1, 0);
    tb.start();
    transaction first(0x1120, tlm::TLM_WRITE_COMMAND, 16);
    transaction second(0x1140, tlm::TLM_WRITE_COMMAND, 16);
    first.data.fill(0xa5);
    second.data.fill(0x5a);
    send(tb.upstream0, first);
    send(tb.upstream1, second);
    drain();
    REQUIRE(first.gp.is_response_ok());
    REQUIRE(second.gp.is_response_ok());
    REQUIRE(tb.remapped.requests.size() == 2);
    REQUIRE(tb.remapped.responses_sent == 2);
    REQUIRE(tb.upstream0.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream0.responses.front().payload == &first.gp);
    REQUIRE(tb.upstream1.responses.front().payload == &second.gp);
    REQUIRE(std::equal(first.data.begin(), first.data.end(), tb.remapped.memory.begin() + 0x20));
    REQUIRE(std::equal(second.data.begin(), second.data.end(), tb.remapped.memory.begin() + 0x40));
    REQUIRE(first.gp.get_ref_count() == 1);
    REQUIRE(second.gp.get_ref_count() == 1);
}

TEST_CASE("AT concurrent requests reach separate targets without remapping absolute addresses", "[router][at][concurrency]") {
    auto& tb = factory::get<testbench>();
    tb.remapped.async_response = true;
    tb.absolute.async_response = true;
    tb.router.set_initiator_base(1, 0);
    tb.start();
    transaction first(0x1120);
    transaction second(0x2120); // absolute target, with no ingress offset
    first.data.fill(0xa5);
    second.data.fill(0x5a);
    send(tb.upstream0, first);
    send(tb.upstream1, second);
    drain();
    REQUIRE(first.gp.is_response_ok());
    REQUIRE(second.gp.is_response_ok());
    REQUIRE(tb.remapped.requests.size() == 1);
    REQUIRE(tb.absolute.requests.size() == 1);
    REQUIRE(tb.remapped.requests.front().address == 0x20);
    REQUIRE(tb.absolute.requests.front().address == 0x2120);
    REQUIRE(tb.upstream0.responses.size() == 1);
    REQUIRE(tb.upstream1.responses.size() == 1);
    REQUIRE(tb.upstream0.responses.front().payload == &first.gp);
    REQUIRE(tb.upstream1.responses.front().payload == &second.gp);
    REQUIRE(std::equal(first.data.begin(), first.data.begin() + 4, tb.remapped.memory.begin() + 0x20));
    REQUIRE(std::equal(second.data.begin(), second.data.begin() + 4, tb.absolute.memory.begin() + 0x20));
    REQUIRE(first.gp.get_ref_count() == 1);
    REQUIRE(second.gp.get_ref_count() == 1);
}

} // namespace router_tests
