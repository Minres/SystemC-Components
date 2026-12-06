// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// Copyright (C) 2022 MachineWare GmbH. Licensed under Apache-2.0.
#include "testbench.h"
#include <factory.h>

namespace {
factory::add<pcie_test> testbench;
} // namespace

TEST_CASE("clock periods and gating", "[pcie][clock]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_clock_input(); });
}

TEST_CASE("unimplemented BARs", "[pcie][bar]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_unimplemented_bar(); });
}

TEST_CASE("read-only configuration registers", "[pcie][configuration]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_readonly_regs(); });
}

TEST_CASE("legacy interrupt pins", "[pcie][interrupt]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_legacy_irqs(); });
}

TEST_CASE("CCI register configuration", "[pcie][cci]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_cci_configuration(); });
}

TEST_CASE("reset and clock waits", "[pcie][reset]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_reset(); });
}

TEST_CASE("function enumeration", "[pcie][enumeration]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_vector_slots(); });
}

TEST_CASE("DMA and DMI invalidation", "[pcie][dma]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_dma(); });
}

TEST_CASE("native target timing and DMI", "[pcie][tlm]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_native_target(); });
}

TEST_CASE("BARs and MSI/MSI-X delivery", "[pcie][interrupt][bar]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_general(); });
}

TEST_CASE("SCC configuration target", "[pcie][configuration][cci]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_configuration_target(); });
}

TEST_CASE("native SCC register accesses and reset", "[pcie][register]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_native_register_access(); });
}

TEST_CASE("concurrent DMA timing", "[pcie][dma][timing]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_concurrent_dma_timing(); });
}

TEST_CASE("nested debug context", "[pcie][register][debug]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_nested_debug_context(); });
}

TEST_CASE("host transport boundaries", "[pcie][clock][dmi]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_host_transport_boundaries(); });
}
