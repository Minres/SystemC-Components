
#include "testbench.h"
#include <factory.h>
#include <scc/memory.h>
#include <tlm/scc/tlm_gp_shared.h>
#include <tlm/scc/tlm_id.h>
#undef CHECK
#include <array>
#include <catch2/catch_all.hpp>
#include <cstdint>

using namespace sc_core;
namespace scc {
factory::add<testbench> tb;

TEST_CASE("memory transfers span any number of pages", "[memory][regression]") {
    auto& mem = factory::get<testbench>().small_pages;
    const unsigned address = GENERATE(0u, 3u);
    std::array<unsigned char, 17> data;
    std::iota(data.begin(), data.end(), 1);
    const auto expected = data;
    tlm::tlm_generic_payload gp;
    gp.set_address(address);
    gp.set_data_ptr(data.data());
    gp.set_data_length(data.size());
    gp.set_streaming_width(data.size());
    gp.set_command(tlm::TLM_WRITE_COMMAND);
    sc_core::sc_time delay;
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    REQUIRE(gp.is_response_ok());
    data.fill(0);
    gp.set_command(tlm::TLM_READ_COMMAND);
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    REQUIRE(gp.is_response_ok());
    REQUIRE(data == expected);
}

TEST_CASE("memory repeats byte enables across pages and host mappings", "[memory][regression]") {
    auto& mem = factory::get<testbench>().small_pages;
    const bool host_mapped = GENERATE(false, true);
    const unsigned address = GENERATE(0u, 3u);
    std::array<unsigned char, 32> host;
    host.fill(0x55);
    if(host_mapped)
        mem.map_host_memory(0, host.size(), host.data());
    std::array<unsigned char, 17> data;
    data.fill(0x55);
    tlm::tlm_generic_payload gp;
    gp.set_address(address);
    gp.set_data_ptr(data.data());
    gp.set_data_length(data.size());
    gp.set_streaming_width(data.size());
    gp.set_command(tlm::TLM_WRITE_COMMAND);
    sc_core::sc_time delay;
    REQUIRE(mem.handle_operation(gp, delay) == data.size());

    // A short mask must repeat, including when a page ends midway through it.
    std::unique_ptr<unsigned char[]> enables(new unsigned char[2]{0xff, 0});
    gp.set_byte_enable_ptr(enables.get());
    gp.set_byte_enable_length(2);
    std::iota(data.begin(), data.end(), 1);
    const auto values = data;
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    REQUIRE(gp.is_response_ok());

    gp.set_byte_enable_ptr(nullptr);
    data.fill(0);
    gp.set_command(tlm::TLM_READ_COMMAND);
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    for(size_t i = 0; i < data.size(); ++i)
        REQUIRE(data[i] == (i % 2 ? 0x55 : values[i]));

    gp.set_byte_enable_ptr(enables.get());
    data.fill(0xa5);
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    for(size_t i = 0; i < data.size(); ++i)
        REQUIRE(data[i] == (i % 2 ? 0xa5 : values[i]));

    gp.set_byte_enable_length(0);
    REQUIRE(mem.handle_operation(gp, delay) == 0);
    REQUIRE(gp.get_response_status() == tlm::TLM_BYTE_ENABLE_ERROR_RESPONSE);
    if(host_mapped)
        mem.unmap_host_memory(0, host.size());
}

TEST_CASE("memory reads later allocated pages after an unallocated page", "[memory][regression]") {
    auto& mem = factory::get<testbench>().small_pages;
    std::array<unsigned char, 4> written{{1, 2, 3, 4}};
    tlm::tlm_generic_payload gp;
    gp.set_address(64);
    gp.set_data_ptr(written.data());
    gp.set_data_length(written.size());
    gp.set_streaming_width(written.size());
    gp.set_command(tlm::TLM_WRITE_COMMAND);
    sc_core::sc_time delay;
    REQUIRE(mem.handle_operation(gp, delay) == written.size());
    std::array<unsigned char, 12> data{};
    gp.set_address(56);
    gp.set_data_ptr(data.data());
    gp.set_data_length(data.size());
    gp.set_streaming_width(data.size());
    gp.set_command(tlm::TLM_READ_COMMAND);
    REQUIRE(mem.handle_operation(gp, delay) == data.size());
    REQUIRE(std::equal(written.begin(), written.end(), data.begin() + 8));
}

TEST_CASE("host memory transfers stop at the mapped boundary", "[memory][regression]") {
    auto& dut = factory::get<testbench>();
    std::array<unsigned char, 8> host{{1, 2, 3, 4, 0xa5, 0xa5, 0xa5, 0xa5}};
    std::array<unsigned char, 8> data{{11, 12, 13, 14, 15, 16, 17, 18}};
    tlm::tlm_generic_payload gp;
    gp.set_address(514);
    gp.set_data_ptr(data.data());
    gp.set_data_length(data.size());
    gp.set_streaming_width(data.size());
    sc_core::sc_time delay;

    SECTION("writes preserve bytes beyond the mapping") {
        dut.mem.map_host_memory(512, 4, host.data());
        gp.set_command(tlm::TLM_WRITE_COMMAND);
        REQUIRE(dut.mem.handle_operation(gp, delay) == 8);
        REQUIRE(gp.is_response_ok());
        const std::array<unsigned char, 8> expected{{1, 2, 11, 12, 0xa5, 0xa5, 0xa5, 0xa5}};
        REQUIRE(host == expected);
    }
    SECTION("reads stay within the host allocation") {
        std::unique_ptr<unsigned char[]> allocation(new unsigned char[4]{1, 2, 3, 4});
        dut.mem.map_host_memory(512, 4, allocation.get());
        gp.set_command(tlm::TLM_READ_COMMAND);
        REQUIRE(dut.mem.handle_operation(gp, delay) == 8);
        REQUIRE(gp.is_response_ok());
        REQUIRE(data[0] == 3);
        REQUIRE(data[1] == 4);
    }
    SECTION("byte enabled writes preserve bytes beyond the mapping") {
        dut.mem.map_host_memory(512, 4, host.data());
        std::array<unsigned char, 8> enables{{0xff, 0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff}};
        gp.set_command(tlm::TLM_WRITE_COMMAND);
        gp.set_byte_enable_ptr(enables.data());
        gp.set_byte_enable_length(enables.size());
        REQUIRE(dut.mem.handle_operation(gp, delay) == 8);
        REQUIRE(gp.is_response_ok());
        const std::array<unsigned char, 8> expected{{1, 2, 11, 4, 0xa5, 0xa5, 0xa5, 0xa5}};
        REQUIRE(host == expected);
    }
    dut.mem.unmap_host_memory(512, 4);
}

template <typename T> void prepare_trans(tlm::tlm_generic_payload& trans, tlm::tlm_command cmd, uint64_t addr, T val) {
    unsigned len = cmd == tlm::TLM_IGNORE_COMMAND ? 0 : sizeof(val);
    unsigned char* data = len ? new unsigned char[len] : nullptr;
    if(cmd == tlm::TLM_WRITE_COMMAND) {
        memcpy(data, &val, len);
        trans.set_command(cmd);
    }
    if(cmd == tlm::TLM_READ_COMMAND) {
        memset(data, 0, len);
        trans.set_command(tlm::TLM_READ_COMMAND);
    }
    trans.set_address(addr);
    trans.set_data_ptr(data);
    trans.set_data_length(len);
    trans.set_streaming_width(len);
    trans.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
}

TEST_CASE("simple_read_write_with_host_memory-map", "[memory][tlm-level]") {
    auto& dut = factory::get<testbench>();
    std::array<unsigned char, 256> ref_data;
    auto val = 256;
    for(auto& e : ref_data)
        e = --val;
    dut.rst.write(true);
    sc_start(10 * dut.clk.read());
    dut.rst.write(false);
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        tlm::scc::tlm_id_extension ext(&gp);
        gp.set_extension(&ext);
        sc_core::sc_time t;
        for(uint64_t addr = 0; addr < 1024; addr += sizeof(uint64_t)) {
            prepare_trans(gp, tlm::TLM_WRITE_COMMAND, addr, 123456789ULL);
            dut.isck->b_transport(gp, t);
            delete[] gp.get_data_ptr();
            sc_start(dut.clk.read());
        }
        gp.set_extension<tlm::scc::tlm_id_extension>(nullptr);
    }
    {
        tlm::tlm_generic_payload gp;
        prepare_trans(gp, tlm::TLM_READ_COMMAND, 256, 0ULL);
        sc_core::sc_time t;
        dut.isck->b_transport(gp, t);
        uint64_t res;
        memcpy(&res, gp.get_data_ptr(), sizeof(uint64_t));
        REQUIRE(res == 123456789ULL);
        delete[] gp.get_data_ptr();
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        gp.set_command(tlm::TLM_IGNORE_COMMAND);
        gp.set_address(256);
        gp.set_data_ptr(nullptr);
        gp.set_data_length(0);
        gp.set_streaming_width(0);
        gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        auto ext = new scc::host_mem_map_extension(ref_data.data(), 256);
        gp.set_extension(ext);
        dut.isck->transport_dbg(gp);
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        prepare_trans(gp, tlm::TLM_READ_COMMAND, 256, 0ULL);
        sc_core::sc_time t;
        dut.isck->b_transport(gp, t);
        uint64_t res;
        memcpy(&res, gp.get_data_ptr(), sizeof(uint64_t));
        REQUIRE(res == 0xf8f9fafbfcfdfeffULL);
        delete[] gp.get_data_ptr();
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        prepare_trans(gp, tlm::TLM_READ_COMMAND, 384, 0ULL);
        sc_core::sc_time t;
        dut.isck->b_transport(gp, t);
        uint64_t res;
        memcpy(&res, gp.get_data_ptr(), sizeof(uint64_t));
        REQUIRE(res == 0x78797a7b7c7d7e7fULL);
        delete[] gp.get_data_ptr();
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        gp.set_command(tlm::TLM_IGNORE_COMMAND);
        gp.set_address(256);
        gp.set_data_ptr(nullptr);
        gp.set_data_length(0);
        gp.set_streaming_width(0);
        gp.set_response_status(tlm::TLM_INCOMPLETE_RESPONSE);
        auto ext = new scc::host_mem_map_extension(256);
        gp.set_extension(ext);
        dut.isck->transport_dbg(gp);
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        prepare_trans(gp, tlm::TLM_READ_COMMAND, 256, 0ULL);
        sc_core::sc_time t;
        dut.isck->b_transport(gp, t);
        uint64_t res;
        memcpy(&res, gp.get_data_ptr(), sizeof(uint64_t));
        REQUIRE(res == 123456789ULL);
        delete[] gp.get_data_ptr();
    }
    sc_start(dut.clk.read());
    {
        tlm::tlm_generic_payload gp;
        prepare_trans(gp, tlm::TLM_READ_COMMAND, 256, 0ULL);
        sc_core::sc_time t;
        dut.isck->b_transport(gp, t);
        uint64_t res;
        memcpy(&res, gp.get_data_ptr(), sizeof(uint64_t));
        REQUIRE(res == 123456789ULL);
        delete[] gp.get_data_ptr();
    }
    sc_start(dut.clk.read());
}

} // namespace scc
