#include "testbench.h"
#include <factory.h>
#undef CHECK
#include <catch2/catch_test_macros.hpp>

namespace router_tests {
factory::add<testbench> registration;

TEST_CASE("blocking transport decodes boundaries gaps and singleton ranges", "[router][routing]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    for(auto address : {0x1100u, 0x1120u, 0x11ffu}) {
        transaction tx(address, tlm::TLM_WRITE_COMMAND, 1);
        auto delay = sc_core::SC_ZERO_TIME;
        tb.blocking(tb.upstream0, tx.gp, delay);
        REQUIRE(tx.gp.is_response_ok());
        REQUIRE(tb.remapped.blocking.back().address == address - 0x1100);
        REQUIRE(tb.remapped.blocking.back().payload == &tx.gp);
    }
    for(auto address : {0x2100u, 0x2120u, 0x21ffu}) {
        transaction tx(address, tlm::TLM_READ_COMMAND, 1);
        auto delay = sc_core::SC_ZERO_TIME;
        tb.blocking(tb.upstream0, tx.gp, delay);
        REQUIRE(tx.gp.is_response_ok());
        REQUIRE(tb.absolute.blocking.back().address == address);
    }
    transaction singleton(0x3100, tlm::TLM_WRITE_COMMAND, 1);
    auto delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream0, singleton.gp, delay);
    REQUIRE(singleton.gp.is_response_ok());
    REQUIRE(tb.single.blocking.size() == 1);
    REQUIRE(tb.single.blocking.back().address == 0);

    for(auto address : {0x10ffu, 0x1200u, 0x20ffu, 0x2200u, 0x30ffu, 0x3101u}) {
        CAPTURE(address);
        transaction tx(address);
        delay = sc_core::SC_ZERO_TIME;
        tb.blocking(tb.upstream0, tx.gp, delay);
        REQUIRE(tx.gp.get_response_status() == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        REQUIRE(delay == sc_core::SC_ZERO_TIME);
    }
    REQUIRE(tb.remapped.blocking.size() == 3);
    REQUIRE(tb.absolute.blocking.size() == 3);
    REQUIRE(tb.high.blocking.empty());
}

TEST_CASE("blocking transport adds the per initiator base before decoding", "[router][translation]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction tx(0x120);
    auto delay = ns(5);
    tb.blocking(tb.upstream1, tx.gp, delay);
    REQUIRE(tx.gp.is_response_ok());
    REQUIRE(tb.remapped.blocking.size() == 1);
    REQUIRE(tb.remapped.blocking.front().address == 0x20);
    REQUIRE(tb.absolute.blocking.empty());
    REQUIRE(delay == ns(12));
}

TEST_CASE("blocking transport preserves payload metadata data and target errors", "[router][payload]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction write(0x1120, tlm::TLM_WRITE_COMMAND, 8);
    unsigned char enables[]{0xff, 0};
    write.gp.set_byte_enable_ptr(enables);
    write.gp.set_byte_enable_length(2);
    write.gp.set_streaming_width(4);
    auto delay = ns(5);
    tb.blocking(tb.upstream0, write.gp, delay);
    const auto& seen = tb.remapped.blocking.back();
    REQUIRE(seen.payload == &write.gp);
    REQUIRE(seen.command == tlm::TLM_WRITE_COMMAND);
    REQUIRE(seen.length == 8);
    REQUIRE(seen.streaming_width == 4);
    REQUIRE(seen.byte_enables == enables);
    REQUIRE(seen.byte_enable_length == 2);
    REQUIRE(seen.marker == &write.marker);
    REQUIRE(seen.delay == ns(5));
    REQUIRE(delay == ns(12));
    REQUIRE(write.gp.is_response_ok());
    REQUIRE(write.gp.is_dmi_allowed());

    transaction read(0x1120);
    read.gp.set_command(tlm::TLM_READ_COMMAND);
    delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream0, read.gp, delay);
    REQUIRE(read.gp.is_response_ok());
    REQUIRE(read.data[0] == write.data[4]);
    REQUIRE(read.data[1] == 0);
    REQUIRE(read.data[2] == write.data[6]);
    REQUIRE(read.data[3] == 0);

    tb.remapped.response = tlm::TLM_COMMAND_ERROR_RESPONSE;
    transaction rejected(0x1120);
    delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream0, rejected.gp, delay);
    REQUIRE(rejected.gp.get_response_status() == tlm::TLM_COMMAND_ERROR_RESPONSE);
}

TEST_CASE("blocking and debug fallback preserve the effective address", "[router][default]") {
    auto& tb = factory::get<testbench>();
    tb.router.set_default_target(0); // A target with a nonzero, remapped range.
    tb.start();
    transaction blocking(0x4000);
    auto delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream1, blocking.gp, delay);
    REQUIRE(blocking.gp.is_response_ok());
    REQUIRE(tb.remapped.blocking.size() == 1);
    REQUIRE(tb.remapped.blocking.front().address == 0x5000);

    transaction debug(0x4000);
    REQUIRE(tb.upstream1.socket->transport_dbg(debug.gp) == tb.remapped.debug_count);
    REQUIRE(tb.remapped.debug.size() == 1);
    REQUIRE(tb.remapped.debug.front().address == 0x5000);
    REQUIRE(tb.absolute.blocking.empty());
    REQUIRE(tb.absolute.debug.empty());
}

TEST_CASE("debug transport routes reads writes and reports the target byte count", "[router][debug]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction write(0x120);
    REQUIRE(tb.upstream1.socket->transport_dbg(write.gp) == 3);
    REQUIRE(tb.remapped.debug.back().address == 0x20);
    transaction read(0x1120, tlm::TLM_READ_COMMAND);
    read.data.fill(0);
    REQUIRE(tb.upstream0.socket->transport_dbg(read.gp) == 3);
    REQUIRE(std::equal(read.data.begin(), read.data.begin() + 4, write.data.begin()));
    REQUIRE(read.gp.is_response_ok());

    transaction absolute(0x2120);
    REQUIRE(tb.upstream0.socket->transport_dbg(absolute.gp) == 3);
    REQUIRE(tb.absolute.debug.back().address == 0x2120);
    transaction missing(0x5000);
    REQUIRE(tb.upstream0.socket->transport_dbg(missing.gp) == 0);
    REQUIRE(missing.gp.get_response_status() == tlm::TLM_ADDRESS_ERROR_RESPONSE);
    REQUIRE(tb.remapped.debug.size() == 2);
    REQUIRE(tb.absolute.debug.size() == 1);
}

TEST_CASE("DMI maps bounds pointer permissions and latency to the upstream view", "[router][dmi]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction tx(0x120, tlm::TLM_READ_COMMAND);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream1.socket->get_direct_mem_ptr(tx.gp, grant));
    REQUIRE(tb.remapped.dmi.size() == 1);
    REQUIRE(tb.remapped.dmi.front().address == 0x20);
    REQUIRE(grant.get_start_address() == 0x100);
    REQUIRE(grant.get_end_address() == 0x1ff);
    REQUIRE(grant.get_dmi_ptr() == tb.remapped.memory.data());
    REQUIRE(grant.get_dmi_ptr() + (0x120 - grant.get_start_address()) == &tb.remapped.memory[0x20]);
    REQUIRE(grant.is_read_allowed());
    REQUIRE(grant.is_write_allowed());
    REQUIRE(grant.get_read_latency() == ns(2));
    REQUIRE(grant.get_write_latency() == ns(3));
    REQUIRE(tb.absolute.dmi.empty());
}

TEST_CASE("DMI clips oversized grants with and without remapping", "[router][dmi]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    tb.remapped.dmi_end = 0xfff;
    transaction mapped(0x1120);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream0.socket->get_direct_mem_ptr(mapped.gp, grant));
    REQUIRE(grant.get_start_address() == 0x1100);
    REQUIRE(grant.get_end_address() == 0x11ff);

    tb.absolute.dmi_end = 0x2fff;
    transaction absolute(0x1120); // upstream1 adds 0x1000
    REQUIRE(tb.upstream1.socket->get_direct_mem_ptr(absolute.gp, grant));
    REQUIRE(tb.absolute.dmi.back().address == 0x2120);
    REQUIRE(grant.get_start_address() == 0x1100);
    REQUIRE(grant.get_end_address() == 0x11ff);
    REQUIRE(grant.get_dmi_ptr() == tb.absolute.memory.data());
}

TEST_CASE("DMI rejects unmapped addresses and propagates target denial", "[router][dmi]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction missing(0x4000);
    tlm::tlm_dmi grant;
    REQUIRE_FALSE(tb.upstream1.socket->get_direct_mem_ptr(missing.gp, grant));
    REQUIRE(missing.gp.get_response_status() == tlm::TLM_ADDRESS_ERROR_RESPONSE);
    REQUIRE(tb.remapped.dmi.empty());
    REQUIRE(tb.absolute.dmi.empty());
    REQUIRE(tb.single.dmi.empty());
    REQUIRE(tb.high.dmi.empty());

    tb.remapped.grant_dmi = false;
    transaction denied(0x1120);
    REQUIRE_FALSE(tb.upstream0.socket->get_direct_mem_ptr(denied.gp, grant));
    REQUIRE(tb.remapped.dmi.size() == 1);
}

TEST_CASE("DMI retains read only permissions and clips a singleton grant", "[router][dmi]") {
    auto& tb = factory::get<testbench>();
    tb.single.permissions = tlm::tlm_dmi::DMI_ACCESS_READ;
    tb.start();
    transaction tx(0x3100, tlm::TLM_READ_COMMAND, 1);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream0.socket->get_direct_mem_ptr(tx.gp, grant));
    REQUIRE(tb.single.dmi.size() == 1);
    REQUIRE(tb.single.dmi.front().address == 0);
    REQUIRE(grant.get_start_address() == 0x3100);
    REQUIRE(grant.get_end_address() == 0x3100);
    REQUIRE(grant.is_read_allowed());
    REQUIRE_FALSE(grant.is_write_allowed());
    REQUIRE(grant.get_dmi_ptr() == tb.single.memory.data());
}

TEST_CASE("DMI remaps a decoded target even when it is also the default", "[router][dmi][regression]") {
    auto& tb = factory::get<testbench>();
    tb.router.set_default_target(0);
    tb.start();
    transaction tx(0x1120);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream0.socket->get_direct_mem_ptr(tx.gp, grant));
    REQUIRE(tb.remapped.dmi.back().address == 0x20);
    REQUIRE(grant.get_start_address() == 0x1100);
    REQUIRE(grant.get_end_address() == 0x11ff);
}

TEST_CASE("DMI fallback does not clip a grant to an unrelated mapped window", "[router][dmi][regression]") {
    auto& tb = factory::get<testbench>();
    tb.router.set_default_target(0);
    tb.remapped.dmi_start = 0x5000;
    tb.remapped.dmi_end = 0x50ff;
    tb.start();
    transaction tx(0x4000);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream1.socket->get_direct_mem_ptr(tx.gp, grant));
    REQUIRE(tb.remapped.dmi.back().address == 0x5000);
    REQUIRE(grant.get_start_address() == 0x4000);
    REQUIRE(grant.get_end_address() == 0x40ff);
    REQUIRE(grant.get_dmi_ptr() == tb.remapped.memory.data());
}

TEST_CASE("transport and DMI support ranges ending at the maximum address", "[router][boundary]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    const auto max_address = std::numeric_limits<uint64_t>::max();
    for(auto address : {testbench::high_base, max_address}) {
        transaction tx(address, tlm::TLM_WRITE_COMMAND, 1);
        auto delay = sc_core::SC_ZERO_TIME;
        tb.blocking(tb.upstream0, tx.gp, delay);
        REQUIRE(tx.gp.is_response_ok());
        REQUIRE(tb.high.blocking.back().address == address);
    }
    transaction tx(max_address, tlm::TLM_READ_COMMAND, 1);
    tlm::tlm_dmi grant;
    REQUIRE(tb.upstream0.socket->get_direct_mem_ptr(tx.gp, grant));
    REQUIRE(grant.get_start_address() == testbench::high_base);
    REQUIRE(grant.get_end_address() == max_address);
}

TEST_CASE("DMI invalidations reach each initiator in its own address view", "[router][dmi]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    tb.remapped.socket->invalidate_direct_mem_ptr(0x20, 0x3f);
    REQUIRE(tb.upstream0.invalidations.size() == 1);
    REQUIRE(tb.upstream1.invalidations.size() == 1);
    REQUIRE(tb.upstream0.invalidations[0] == std::make_pair(uint64_t{0x1120}, uint64_t{0x113f}));
    REQUIRE(tb.upstream1.invalidations[0] == std::make_pair(uint64_t{0x120}, uint64_t{0x13f}));
    tb.absolute.socket->invalidate_direct_mem_ptr(0x2120, 0x213f);
    REQUIRE(tb.upstream0.invalidations.size() == 2);
    REQUIRE(tb.upstream1.invalidations.size() == 2);
    REQUIRE(tb.upstream0.invalidations[1] == std::make_pair(uint64_t{0x2120}, uint64_t{0x213f}));
    REQUIRE(tb.upstream1.invalidations[1] == std::make_pair(uint64_t{0x1120}, uint64_t{0x113f}));
}

TEST_CASE("memory map collection reports sorted ranges and restores the extension", "[router][map]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    tlm::scc::memory_node root;
    tlm::scc::memory_map_extension extension(root);
    transaction tx(0, tlm::TLM_IGNORE_COMMAND);
    tx.gp.set_extension(&extension);
    const auto count = tb.upstream0.socket->transport_dbg(tx.gp);
    const bool restored = tx.gp.get_extension<tlm::scc::memory_map_extension>() == &extension;
    tx.gp.clear_extension<tlm::scc::memory_map_extension>();
    REQUIRE(count == 0);
    REQUIRE(restored);
    REQUIRE(root.name == tb.router.name());
    REQUIRE(root.elemets.size() == 4);
    REQUIRE(root.elemets[0].start == 0x1100);
    REQUIRE(root.elemets[0].end == 0x11ff);
    REQUIRE(root.elemets[1].start == 0x2100);
    REQUIRE(root.elemets[1].end == 0x21ff);
    REQUIRE(root.elemets[2].start == 0x3100);
    REQUIRE(root.elemets[2].end == 0x3100);
    REQUIRE(root.elemets[3].end == std::numeric_limits<uint64_t>::max());
    REQUIRE(tb.remapped.debug.size() == 1);
    REQUIRE(tb.absolute.debug.size() == 1);
    REQUIRE(tb.single.debug.size() == 1);
    REQUIRE(tb.high.debug.size() == 1);
}

TEST_CASE("memory map collection applies a nonzero offset exactly once", "[router][map][regression]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    tlm::scc::memory_node root;
    tlm::scc::memory_map_extension extension(root);
    extension.offset = 0x100;
    transaction tx(0, tlm::TLM_IGNORE_COMMAND);
    tx.gp.set_extension(&extension);
    tb.upstream0.socket->transport_dbg(tx.gp);
    tx.gp.clear_extension<tlm::scc::memory_map_extension>();
    REQUIRE(root.elemets.size() == 4);
    REQUIRE(root.elemets[0].start == 0x1200);
    REQUIRE(root.elemets[0].end == 0x12ff);
}

TEST_CASE("memory map collection preserves nested router intervals", "[router][map][regression]") {
    // Build the hierarchy before the first sc_start, just as the factory scaffold does.
    recording_initiator<bus_width> upstream("map_upstream");
    router_type parent("map_parent", 1, 1);
    router_type child("map_child", 1, 1);
    recording_target<bus_width> leaf("map_leaf");
    upstream.socket.bind(parent.target[0]);
    parent.bind_target(child.target[0], 0, 0x1000, 0x1000);
    child.bind_target(leaf.socket, 0, 0x100, 0x100);
    auto& tb = factory::get<testbench>();
    tb.start();

    tlm::scc::memory_node root;
    tlm::scc::memory_map_extension extension(root);
    transaction tx(0, tlm::TLM_IGNORE_COMMAND);
    tx.gp.set_extension(&extension);
    upstream.socket->transport_dbg(tx.gp);
    tx.gp.clear_extension<tlm::scc::memory_map_extension>();
    REQUIRE(root.name == parent.name());
    REQUIRE(root.elemets.size() == 1);
    const auto& branch = root.elemets[0];
    REQUIRE(branch.start == 0x1000);
    REQUIRE(branch.end == 0x1fff);
    REQUIRE(branch.name == child.name());
    REQUIRE(branch.elemets.size() == 1);
    REQUIRE(branch.elemets[0].start == 0x1100);
    REQUIRE(branch.elemets[0].end == 0x11ff);
    REQUIRE(branch.elemets[0].name == leaf.name());
}

TEST_CASE("routing forwards a transaction intact based on its start address", "[router][routing]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction tx(0x11ff, tlm::TLM_WRITE_COMMAND, 4);
    auto delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream0, tx.gp, delay);
    REQUIRE(tx.gp.is_response_ok());
    REQUIRE(tb.remapped.blocking.size() == 1);
    REQUIRE(tb.remapped.blocking.front().address == 0xff);
    REQUIRE(tb.remapped.blocking.front().length == 4);
    REQUIRE(tb.remapped.blocking.front().payload == &tx.gp);
    REQUIRE(tb.absolute.blocking.empty());
    REQUIRE(tb.single.blocking.empty());
    REQUIRE(tb.high.blocking.empty());
}

TEST_CASE("router socket vectors match the configured topology", "[router][configuration]") {
    auto& tb = factory::get<testbench>();
    REQUIRE(tb.router.target.size() == 2);
    REQUIRE(tb.router.initiator.size() == 4);
    REQUIRE(tb.router.target[0].get_bus_width() == bus_width);
    REQUIRE(tb.router.initiator[3].get_bus_width() == bus_width);
    const auto& decoder = tb.router.get_address_decoder();
    REQUIRE(decoder.size() == 4);
    REQUIRE(decoder.getEntry(0x1100) == 0);
    REQUIRE(decoder.getEntry(0x2100) == 1);
    REQUIRE(decoder.getEntry(0x3100) == 2);
    REQUIRE(decoder.getEntry(testbench::high_base) == 3);
}

TEST_CASE("named absolute ranges forward system addresses", "[router][configuration]") {
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction tx(0x1120);
    auto delay = sc_core::SC_ZERO_TIME;
    tb.blocking(tb.upstream1, tx.gp, delay);
    REQUIRE(tx.gp.is_response_ok());
    REQUIRE(tb.absolute.blocking.size() == 1);
    REQUIRE(tb.absolute.blocking.front().address == 0x2120);
    REQUIRE(tb.remapped.blocking.empty());
}

TEST_CASE("set_target_name associates names with socket indices", "[router][configuration]") {
    router_type router("named", 2, 0, true);
    router.set_target_name(1, "ram");
    router.add_target_range("ram", 0x100, 0x100, true);
    router.set_target_name(0, "peripheral");
    router.add_target_range("peripheral", 0x300, 1, false);
    const auto& decoder = router.get_address_decoder();
    REQUIRE(decoder.size() == 2);
    REQUIRE(decoder.getEntry(0x100) == 1);
    REQUIRE(decoder.getEntry(0x1ff) == 1);
    REQUIRE(decoder.getEntry(0x200) == decoder.null_entry);
    REQUIRE(decoder.getEntry(0x300) == 0);
    REQUIRE_NOTHROW(router.end_of_elaboration());
}

TEST_CASE("numeric overlap checks can run on insertion or at end of elaboration", "[router][configuration]") {
    router_type immediate("immediate", 2, 0, true);
    immediate.set_target_range(0, 0x100, 0x100);
    REQUIRE_THROWS_AS(immediate.set_target_range(1, 0x180, 0x100), std::runtime_error);
    router_type deferred("deferred", 2, 0, false);
    deferred.set_target_range(0, 0x100, 0x100);
    REQUIRE_NOTHROW(deferred.set_target_range(1, 0x180, 0x100));
    REQUIRE_THROWS_AS(deferred.end_of_elaboration(), std::runtime_error);
}

TEST_CASE("named overlap checks can run on insertion or at end of elaboration", "[router][configuration]") {
    router_type immediate("immediate", 2, 0, true);
    immediate.set_target_name(0, "first");
    immediate.set_target_name(1, "second");
    immediate.add_target_range("first", 0x100, 0x100);
    REQUIRE_THROWS_AS(immediate.add_target_range("second", 0x180, 0x100), std::runtime_error);
    router_type deferred("deferred", 2, 0, false);
    deferred.set_target_name(0, "first");
    deferred.set_target_name(1, "second");
    deferred.add_target_range("first", 0x100, 0x100);
    REQUIRE_NOTHROW(deferred.add_target_range("second", 0x180, 0x100));
    REQUIRE_THROWS_AS(deferred.end_of_elaboration(), std::runtime_error);
}

TEST_CASE("adjacent named and numeric ranges validate without overlap", "[router][configuration]") {
    router_type router("adjacent", 2, 0, true);
    router.set_target_range(0, 0x100, 0x100);
    router.set_target_name(1, "adjacent");
    REQUIRE_NOTHROW(router.add_target_range("adjacent", 0x200, 0x100));
    REQUIRE_NOTHROW(router.end_of_elaboration());
    REQUIRE(router.get_address_decoder().getEntry(0x1ff) == 0);
    REQUIRE(router.get_address_decoder().getEntry(0x200) == 1);
}

TEST_CASE("custom optional target sockets forward blocking debug and DMI requests", "[router][configuration]") {
    using optional_socket = tlm::tlm_target_socket<bus_width, tlm::tlm_base_protocol_types, 1, sc_core::SC_ZERO_OR_MORE_BOUND>;
    scc::router<bus_width, optional_socket> router("optional", 1, 1);
    recording_initiator<bus_width> upstream("optional_upstream");
    recording_target<bus_width> downstream("optional_downstream");
    upstream.socket.bind(router.target[0]);
    router.bind_target(downstream.socket, 0, 0x100, 0x100);
    auto& tb = factory::get<testbench>();
    tb.start();
    transaction write(0x120);
    auto delay = sc_core::SC_ZERO_TIME;
    tb.blocking(upstream, write.gp, delay);
    REQUIRE(write.gp.is_response_ok());
    REQUIRE(downstream.blocking.size() == 1);
    REQUIRE(downstream.blocking.front().address == 0x20);
    transaction read(0x120, tlm::TLM_READ_COMMAND);
    read.data.fill(0);
    REQUIRE(upstream.socket->transport_dbg(read.gp) == 3);
    REQUIRE(std::equal(read.data.begin(), read.data.begin() + 4, write.data.begin()));
    transaction dmi(0x120);
    tlm::tlm_dmi grant;
    REQUIRE(upstream.socket->get_direct_mem_ptr(dmi.gp, grant));
    REQUIRE(grant.get_start_address() == 0x100);
    REQUIRE(grant.get_end_address() == 0x1ff);
    REQUIRE(grant.get_dmi_ptr() == downstream.memory.data());
}

TEST_CASE("blocking transport serializes concurrent callers of one target", "[router][concurrency]") {
    auto& tb = factory::get<testbench>();
    tb.remapped.blocking_wait = ns(20);
    tb.start();
    transaction first(0x1120), second(0x140);
    first.data.fill(0xa5);
    second.data.fill(0x5a);
    auto delay0 = sc_core::SC_ZERO_TIME;
    auto delay1 = sc_core::SC_ZERO_TIME;
    const auto start = sc_core::sc_time_stamp();
    const auto process0 = sc_core::sc_spawn([&]() { tb.upstream0.socket->b_transport(first.gp, delay0); });
    const auto process1 = sc_core::sc_spawn([&]() { tb.upstream1.socket->b_transport(second.gp, delay1); });
    sc_core::sc_start(ns(1000), sc_core::SC_EXIT_ON_STARVATION);
    REQUIRE(process0.terminated());
    REQUIRE(process1.terminated());
    REQUIRE(first.gp.is_response_ok());
    REQUIRE(second.gp.is_response_ok());
    REQUIRE(tb.remapped.blocking.size() == 2);
    REQUIRE(tb.remapped.max_active_blocking == 1);
    REQUIRE(sc_core::sc_time_stamp() - start == ns(40));
    REQUIRE(delay0 == ns(7));
    REQUIRE(delay1 == ns(7));
    REQUIRE(std::equal(first.data.begin(), first.data.begin() + 4, tb.remapped.memory.begin() + 0x20));
    REQUIRE(std::equal(second.data.begin(), second.data.begin() + 4, tb.remapped.memory.begin() + 0x40));
}

TEST_CASE("blocking transport allows different targets to run concurrently", "[router][concurrency]") {
    auto& tb = factory::get<testbench>();
    tb.remapped.blocking_wait = ns(20);
    tb.absolute.blocking_wait = ns(20);
    tb.start();
    transaction first(0x1120), second(0x1120);
    auto delay0 = sc_core::SC_ZERO_TIME;
    auto delay1 = sc_core::SC_ZERO_TIME;
    const auto start = sc_core::sc_time_stamp();
    const auto process0 = sc_core::sc_spawn([&]() { tb.upstream0.socket->b_transport(first.gp, delay0); });
    const auto process1 = sc_core::sc_spawn([&]() { tb.upstream1.socket->b_transport(second.gp, delay1); });
    sc_core::sc_start(ns(1000), sc_core::SC_EXIT_ON_STARVATION);
    REQUIRE(process0.terminated());
    REQUIRE(process1.terminated());
    REQUIRE(first.gp.is_response_ok());
    REQUIRE(second.gp.is_response_ok());
    REQUIRE(tb.remapped.blocking.size() == 1);
    REQUIRE(tb.absolute.blocking.size() == 1);
    REQUIRE(tb.remapped.blocking.front().address == 0x20);
    REQUIRE(tb.absolute.blocking.front().address == 0x2120);
    REQUIRE(sc_core::sc_time_stamp() - start == ns(20));
}

} // namespace router_tests
