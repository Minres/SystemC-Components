// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH
#include "factory.h"
#include "testbench.h"
#include <sstream>

namespace {
using msg = ::pci::pci_message;
using route = ::pci::message_route;
using status = ::pci::message_status;
struct message_endpoint : scc::pci::device {
    ::pci::pci_target_socket pci_in{"pci_in"};
    message_endpoint(sc_core::sc_module_name name)
    : device(name, TEST_CONFIG) {}
};
struct message_receiver : sc_core::sc_module {
    tlm_utils::simple_target_socket<message_receiver, scc::LT> in{"in"};
    std::vector<msg> received;
    status result = status::success;
    message_receiver(sc_core::sc_module_name name)
    : sc_module(name) {
        in.register_b_transport(this, &message_receiver::transport);
    }
    void transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) {
        msg message;
        REQUIRE(::pci::pci_message_from_tlm(tx, message));
        received.push_back(message); // Owning copy must outlive the sender's stack.
        delay += sc_core::sc_time(5, sc_core::SC_NS);
        message.status = result;
        ::pci::pci_message_complete(tx, message);
    }
};
struct message_test : test_base {
    scc::pci::host host{"host", true, 0, 0};
    message_endpoint first{"first"}, second{"second"}, unhandled{"unhandled"};
    message_receiver root_rx{"root_rx"}, first_rx{"first_rx"}, second_rx{"second_rx"};
    tlm_utils::simple_initiator_socket<message_test, scc::LT> config{"config"}, root_tx{"root_tx"}, endpoint_tx{"endpoint_tx"};
    tlm_utils::simple_target_socket<message_test, scc::LT> dma_sink{"dma_sink"};
    sc_core::sc_vector<::tlm::scc::tlm_signal_bool_in> irq_in{"irq_in", 4};
    unsigned dma_calls = 0;
    message_test(sc_core::sc_module_name name = "messages")
    : test_base(name) {
        host.clk(clk);
        first.clk(clk);
        second.clk(clk);
        unhandled.clk(clk);
        bind_reset(host);
        bind_reset(first);
        bind_reset(second);
        bind_reset(unhandled);
        host.pci_out[8](first.pci_in);
        host.pci_out[9](second.pci_in);
        host.pci_out[10](unhandled.pci_in);
        host.pci_out[11].stub();
        host.irq_a(irq_in[0]);
        host.irq_b(irq_in[1]);
        host.irq_c(irq_in[2]);
        host.irq_d(irq_in[3]);
        for(auto& irq : irq_in)
            irq.register_nb_transport([](auto&, auto&, auto&) { return tlm::TLM_COMPLETED; });
        config(host.cfg_in);
        root_tx(host.message_in);
        endpoint_tx(first.message_in);
        host.message_out(root_rx.in);
        first.message_out(first_rx.in);
        second.message_out(second_rx.in);
        host.dma_out(dma_sink);
        dma_sink.register_b_transport(this, &message_test::dma);
    }
    void dma(tlm::tlm_generic_payload& tx, sc_core::sc_time&) {
        ++dma_calls;
        tx.set_response_status(tlm::TLM_OK_RESPONSE);
    }
    void set_reset(bool value) { write_reset(value); }
    void clear() {
        root_rx.received.clear();
        first_rx.received.clear();
        second_rx.received.clear();
        root_rx.result = first_rx.result = second_rx.result = status::success;
        host.pcie = first.pcie = second.pcie = true;
        dma_calls = 0;
    }
    static msg vendor(route routing = route::id, unsigned destination = 8) {
        msg message;
        message.format = ::pci::message_format::msgd;
        message.route = routing;
        message.destination_id = destination;
        message.code = ::pci::MESSAGE_VENDOR_0;
        message.vendor_id = 0x1122;
        message.vendor_header = 0x12345678;
        message.header = {0x11223344, 0x55667788};
        message.tag = 7;
        message.traffic_class = 3;
        message.attributes = 1;
        message.data = {0, 255, 0x80, 1, 2, 0, 4, 5, 6, 7, 8, 9};
        return message;
    }
};
factory::add<message_test> message_fixture;
} // namespace

TEST_CASE("PCIe messages in both directions", "[pcie][message]") {
    auto& t = factory::get<message_test>();
    t.run_case([&] {
        t.clear();
        auto message = message_test::vendor();
        auto delay = sc_core::sc_time(2, sc_core::SC_NS);
        auto now = sc_core::sc_time_stamp();
        ::pci::pci_message_transport(*t.root_tx.operator->(), message, delay);
        REQUIRE(message.is_ok());
        REQUIRE(t.first_rx.received.size() == 1);
        const auto& received = t.first_rx.received.front();
        CHECK(received.data == message.data);
        CHECK(received.vendor_id == message.vendor_id);
        CHECK(received.vendor_header == message.vendor_header);
        CHECK(received.header == message.header);
        CHECK(received.tag == 7);
        CHECK(received.traffic_class == 3);
        CHECK(delay == sc_core::sc_time(7, sc_core::SC_NS));
        CHECK(sc_core::sc_time_stamp() == now);
        message.route = route::root;
        message.requester_id = 0xffff; // Host must use the actual socket identity.
        ::pci::pci_message_transport(*t.endpoint_tx.operator->(), message, delay);
        REQUIRE(message.is_ok());
        REQUIRE(t.root_rx.received.size() == 1);
        CHECK(t.root_rx.received[0].requester_id == 8);
        CHECK(t.root_rx.received[0].data == received.data);
        message.data.assign(12, 0xaa);
        CHECK(t.root_rx.received[0].data[0] == 0);
        CHECK(delay == sc_core::sc_time(12, sc_core::SC_NS));
        CHECK(t.dma_calls == 0);
    });
}
TEST_CASE("PCIe message routing and unsupported recipients", "[pcie][message]") {
    auto& t = factory::get<message_test>();
    t.run_case([&] {
        t.clear();
        auto message = message_test::vendor(route::id, 9);
        auto delay = sc_core::SC_ZERO_TIME;
        t.first.send_message(t.first.pci_in, message, delay);
        REQUIRE(message.is_ok());
        REQUIRE(t.second_rx.received.size() == 1);
        CHECK(t.second_rx.received[0].requester_id == 8);
        CHECK(t.root_rx.received.empty());
        for(auto id : {11u, 12u, 0x100u}) {
            message.destination_id = id;
            t.host.send_message(message, delay);
            CHECK(message.status == status::unroutable);
        }
        message.destination_id = 10;
        t.host.send_message(message, delay);
        CHECK(message.status == status::unsupported); // Optional receive port unbound.
        t.first_rx.received.clear();
        t.second_rx.received.clear();
        message.route = route::broadcast;
        t.host.send_message(message, delay);
        CHECK(message.status == status::unsupported); // Third function cannot handle it.
        CHECK(t.first_rx.received.size() == 1);
        CHECK(t.second_rx.received.size() == 1);
        t.first.send_message(message, delay);
        CHECK(message.status == status::unsupported); // Endpoint cannot originate a root broadcast.
        message.route = route::address;
        t.host.send_message(message, delay);
        CHECK(message.status == status::unsupported);
        CHECK(t.dma_calls == 0);
    });
}
TEST_CASE("PCIe message validation, PCI mode and reset", "[pcie][message]") {
    auto& t = factory::get<message_test>();
    t.run_case([&] {
        t.clear();
        auto message = message_test::vendor();
        auto delay = sc_core::SC_ZERO_TIME;
        message.data.push_back(1);
        t.host.send_message(message, delay);
        CHECK(message.status == status::malformed);
        message.data.resize(4097);
        t.host.send_message(message, delay);
        CHECK(message.status == status::malformed);
        message = message_test::vendor();
        message.traffic_class = 8;
        t.host.send_message(message, delay);
        CHECK(message.status == status::malformed);
        message = message_test::vendor();
        message.format = ::pci::message_format::msg;
        t.host.send_message(message, delay);
        CHECK(message.status == status::malformed);
        message.data.clear(); // A genuine zero-data Msg is valid.
        t.host.send_message(message, delay);
        CHECK(message.is_ok());
        t.first_rx.received.clear();
        t.first.pcie = false;
        t.host.send_message(message, delay);
        CHECK(message.status == status::disabled);
        t.first.pcie = true;
        t.host.pcie = false;
        t.host.send_message(message, delay);
        CHECK(message.status == status::disabled);
        t.host.pcie = true;
        t.set_reset(true);
        t.host.send_message(message, delay);
        CHECK(message.status == status::disabled);
        t.first.send_message(message, delay);
        CHECK(message.status == status::disabled);
        t.set_reset(false);
        CHECK(t.first_rx.received.empty());
        t.host.send_message(message, delay);
        CHECK(message.is_ok());
        CHECK(t.first_rx.received.size() == 1);
    });
}
TEST_CASE("PCIe message TLM paths do not convert protocols", "[pcie][message]") {
    auto& t = factory::get<message_test>();
    t.run_case([&] {
        t.clear();
        tlm::tlm_generic_payload tx;
        ::pci::pci_message_extension extension;
        extension.message = message_test::vendor();
        tx.set_extension(&extension);
        struct detach {
            tlm::tlm_generic_payload& tx;
            ~detach() { tx.clear_extension<::pci::pci_message_extension>(); }
        } guard{tx};
        tx.set_write();
        std::uint8_t bytes[12]{};
        tx.set_data_ptr(bytes);
        tx.set_data_length(12);
        tx.set_streaming_width(12);
        auto delay = sc_core::sc_time(3, sc_core::SC_NS);
        auto now = sc_core::sc_time_stamp();
        tlm::tlm_phase phase = tlm::BEGIN_REQ;
        CHECK(t.root_tx->nb_transport_fw(tx, phase, delay) == tlm::TLM_COMPLETED);
        CHECK(tx.get_response_status() == tlm::TLM_COMMAND_ERROR_RESPONSE);
        CHECK(t.root_tx->transport_dbg(tx) == 0);
        tlm::tlm_dmi dmi;
        CHECK_FALSE(t.root_tx->get_direct_mem_ptr(tx, dmi));
        CHECK_FALSE(tx.is_dmi_allowed());
        CHECK(t.first_rx.received.empty());
        CHECK(delay == sc_core::sc_time(3, sc_core::SC_NS));
        CHECK(sc_core::sc_time_stamp() == now);
        tx.set_byte_enable_ptr(bytes);
        tx.set_byte_enable_length(1);
        t.root_tx->b_transport(tx, delay);
        CHECK(extension.message.status == status::malformed);
        tx.set_byte_enable_ptr(nullptr);
        tx.set_byte_enable_length(0);
        tx.clear_extension(&extension);
        t.root_tx->b_transport(tx, delay);
        CHECK(tx.get_response_status() == tlm::TLM_COMMAND_ERROR_RESPONSE);
        CHECK(t.first_rx.received.empty());
        std::ostringstream text;
        text << extension.message;
        CHECK(text.str().find("MsgD") != std::string::npos);
    });
}
