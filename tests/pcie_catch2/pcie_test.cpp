// Copyright (C) 2022 MachineWare GmbH. Licensed under Apache-2.0.
// Catch2 cases for the PCIe regression; the original GoogleTest suite is retained.
#include "testbench.h"
#include <factory.h>

namespace {
factory::add<pcie_test> testbench;
} // namespace

TEST_CASE("PCIe clock periods and gating", "[pcie][clock]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_clock_input(); });
}

TEST_CASE("PCIe unimplemented BARs", "[pcie][bar]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_unimplemented_bar(); });
}

TEST_CASE("PCIe read-only configuration registers", "[pcie][configuration]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_readonly_regs(); });
}

TEST_CASE("PCIe legacy interrupt pins", "[pcie][interrupt]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_legacy_irqs(); });
}

TEST_CASE("PCIe CCI register configuration", "[pcie][cci]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_cci_configuration(); });
}

TEST_CASE("PCIe reset and clock waits", "[pcie][reset]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_reset(); });
}

TEST_CASE("PCIe function enumeration", "[pcie][enumeration]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_vector_slots(); });
}

TEST_CASE("PCIe DMA and DMI invalidation", "[pcie][dma]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_dma(); });
}

TEST_CASE("PCIe native target timing and DMI", "[pcie][tlm]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_native_target(); });
}

TEST_CASE("PCIe BARs and MSI/MSI-X delivery", "[pcie][interrupt][bar]") {
    auto& dut = factory::get<pcie_test>();
    dut.run_case([&dut] { dut.test_general(); });
}

