// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// PCIe Catch2 testbench adapted from the extracted VCML regression.
/******************************************************************************
 *                                                                            *
 * Copyright (C) 2022 MachineWare GmbH                                        *
 * All Rights Reserved                                                        *
 *                                                                            *
 ******************************************************************************/

#ifndef SCC_TEST_PCIE_CATCH2_TESTBENCH_H
#define SCC_TEST_PCIE_CATCH2_TESTBENCH_H

#include "register_target.h"
#include "test_base.h"
#include <scc/router.h>
#include <tlm/scc/signal_target_mixin.h>
#include <tlm_utils/simple_initiator_socket.h>
#include <tlm_utils/simple_target_socket.h>

static const ::pci::pci_config TEST_CONFIG = {
    /* pcie            = */ true,
    /* vendor_id       = */ 0x1122,
    /* device_id       = */ 0x3344,
    /* subvendor_id    = */ 0x5566,
    /* subsystem_id    = */ 0x7788,
    /* class_code      = */ ::pci::pci_class_code(0, 0, 0, 0),
    /* latency_timer   = */ 0,
    /* max_latency     = */ 0,
    /* min_grant       = */ 0,
    /* int_pin         = */ ::pci::PCI_IRQ_A,
};

enum : std::uint64_t {
    TEST_REG_OFFSET = 0x0,
    TEST_REG_IO_OFF = 0x4,
    TEST_IRQ_VECTOR = 5,
    TEST_MSIX_NVEC = 128,
    TEST_MSIX_TBL_OFFSET = 0x100,

    PCI_VENDOR_OFFSET = 0x0,
    PCI_DEVICE_OFFSET = 0x2,
    PCI_COMMAND_OFFSET = 0x4,
    PCI_LATENCY_OFFSET = 0xd,
    PCI_HEADER_TYPE = 0xe,
    PCI_BAR0_OFFSET = 0x10,
    PCI_BAR1_OFFSET = 0x14,
    PCI_BAR2_OFFSET = 0x18,
    PCI_BAR3_OFFSET = 0x1c,
    PCI_BAR4_OFFSET = 0x20,
    PCI_BAR5_OFFSET = 0x28,
    PCI_CAP_OFFSET = 0x34,

    PCI_MSI_CTRL_OFF = 0x2,
    PCI_MSI_ADDR_OFF = 0x4,
    PCI_MSI_DATA_OFF = 0x8,
    PCI_MSI_MASK_OFF = 0xc,
    PCI_MSI_PEND_OFF = 0x10,

    PCI_MSIX_CTRL_OFF = 0x2,
    PCI_MSIX_BIR_OFF = 0x4,
    PCI_MSIX_PBA_OFF = 0x8,

    // MMIO space:
    //   0x00000 .. 0x0ffff: PCI CFG area
    //   0x10000 .. 0x1ffff: PCI MMIO area
    //   0x20000 .. 0x20fff: PCI MMIO area (for MSI-X table)
    //   0x40000 .. 0xfffff: PCI MSI area
    MMAP_PCI_CFG_ADDR = 0x0,
    MMAP_PCI_CFG_SIZE = 0x10000,
    MMAP_PCI_MMIO_ADDR = 0x10000,
    MMAP_PCI_MMIO_SIZE = 0x1000,
    MMAP_PCI_MSI_ADDR = 0x40000,
    MMAP_PCI_MSI_SIZE = 0xc0000,

    MMAP_PCI_MSIX_TABLE_ADDR = 0x20000,
    MMAP_PCI_MSIX_TABLE_SIZE = 0x1000,

    // IO space:
    //   0x02000 .. 0x02fff: PCI IO area
    MMAP_PCI_IO_ADDR = 0x2000,
    MMAP_PCI_IO_SIZE = 0x1000,
};

// Keep a permanently unimplemented BAR independent of the BARs declared by
// the other scenarios, so the Catch2 cases can run in any order.
class empty_pcie_device : public scc::pci::device {
public:
    ::pci::pci_target_socket pci_in;
    explicit empty_pcie_device(const sc_core::sc_module_name& name)
    : scc::pci::device(name, TEST_CONFIG)
    , pci_in("PCI_IN") {}
};

class pcie_test_device : public scc::pci::device {
public:
    using ::pci::pci_target::pci_dma_ptr;
    using ::pci::pci_target::pci_dma_read;
    using ::pci::pci_target::pci_dma_write;

    std::uint8_t bar4[MMAP_PCI_MMIO_SIZE];
    tlm_utils::simple_target_socket<pcie_test_device, scc::LT> bar4_in;
    unsigned bar_reads = 0, bar_writes = 0, bar_debugs = 0;
    bool bar_error = false;
    void bar_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) {
        if(bar_error || tx.get_address() >= sizeof(bar4) || tx.get_data_length() > sizeof(bar4) - tx.get_address()) {
            tx.set_response_status(tlm::TLM_ADDRESS_ERROR_RESPONSE);
            return;
        }
        if(tx.is_read()) {
            ++bar_reads;
            std::memcpy(tx.get_data_ptr(), bar4 + tx.get_address(), tx.get_data_length());
        } else {
            ++bar_writes;
            std::memcpy(bar4 + tx.get_address(), tx.get_data_ptr(), tx.get_data_length());
        }
        delay += sc_core::sc_time(7, sc_core::SC_NS);
        tx.set_dmi_allowed(true);
        tx.set_response_status(tlm::TLM_OK_RESPONSE);
    }
    unsigned bar_debug(tlm::tlm_generic_payload& tx) {
        ++bar_debugs;
        auto delay = sc_core::SC_ZERO_TIME;
        bar_transport(tx, delay);
        return tx.is_response_ok() ? tx.get_data_length() : 0;
    }
    bool bar_dmi(tlm::tlm_generic_payload&, tlm::tlm_dmi& dmi) {
        dmi.set_start_address(0);
        dmi.set_end_address(sizeof(bar4) - 1);
        dmi.set_dmi_ptr(bar4);
        dmi.allow_read_write();
        return true;
    }

    ::pci::pci_target_socket pci_in;
    scc::sc_register_w_storage<std::uint32_t> test_reg;
    scc::sc_register_w_storage<std::uint32_t> test_reg_io;
    std::array<scc::sc_register_w_storage<std::uint32_t>, 3> config_array;
    std::array<scc::sc_register_w_storage<std::uint32_t>, 3> config_array_bank1;
    static constexpr unsigned config_bank1_as = 0x100;
    std::uint32_t initial_test_reg = 0;

    void write_test_reg_io(std::uint32_t val) {
        if(val == 0x1234)
            pci_interrupt(true, TEST_IRQ_VECTOR);
        if(val == 0)
            pci_interrupt(false, TEST_IRQ_VECTOR);
    }

    pcie_test_device(const sc_core::sc_module_name& nm)
    : device(nm, TEST_CONFIG)
    , bar4()
    , bar4_in("bar4_in")
    , pci_in("PCI_IN")
    , test_reg("TEST_REG", 1234, *this)
    , test_reg_io("TEST_REG_IO", 0x1234, *this)
    , config_array{{{"CONFIG_ARRAY_0", 10, *this}, {"CONFIG_ARRAY_1", 20, *this}, {"CONFIG_ARRAY_2", 30, *this}}}
    , config_array_bank1{{{"CONFIG_ARRAY_BANK1_0", config_array[0].r.res_val.get_value(), *this},
                          {"CONFIG_ARRAY_BANK1_1", config_array[1].r.res_val.get_value(), *this},
                          {"CONFIG_ARRAY_BANK1_2", config_array[2].r.res_val.get_value(), *this}}} {
        add_register(test_reg, TEST_REG_OFFSET, ::pci::PCI_AS_BAR0, ::pci::PCI_ACCESS_READ_WRITE, true, true);
        add_register(test_reg_io, TEST_REG_IO_OFF, ::pci::PCI_AS_BAR2, ::pci::PCI_ACCESS_READ_WRITE, true, true);
        for(std::size_t i = 0; i < config_array.size(); ++i) {
            add_register(config_array[i], 0x20 + i * 4, ::pci::PCI_AS_BAR0);
            add_register(config_array_bank1[i], 0x20 + i * 4, config_bank1_as);
        }
        initial_test_reg = test_reg.v;
        test_reg_io.r.set_write_cb([this](auto& reg, const auto& value) {
            if(!this->in_reset())
                write_test_reg_io(value);
            reg = value;
            return true;
        });
        pci_declare_bar(2, MMAP_PCI_IO_SIZE, ::pci::PCI_BAR_IO);
        pci_declare_bar(3, MMAP_PCI_MSIX_TABLE_SIZE, ::pci::PCI_BAR_MMIO);
        pci_declare_bar(4, MMAP_PCI_MMIO_SIZE, ::pci::PCI_BAR_MMIO | ::pci::PCI_BAR_PREFETCH | ::pci::PCI_BAR_64);
        bar4_in.register_b_transport(this, &pcie_test_device::bar_transport);
        bar4_in.register_transport_dbg(this, &pcie_test_device::bar_debug);
        bar4_in.register_get_direct_mem_ptr(this, &pcie_test_device::bar_dmi);
        bar_out[4](bar4_in);
        pci_declare_msi_cap(::pci::PCI_MSI_VECTOR | ::pci::PCI_MSI_QMASK32);
        pci_declare_msix_cap(3, TEST_MSIX_NVEC, TEST_MSIX_TBL_OFFSET);
    }

    unsigned int receive(tlm::tlm_generic_payload& tx, const scc::pcie::details::tlm_sbi& info, unsigned int as) override {
        // Bank selection belongs to this test device, not the register type.
        if(as == ::pci::PCI_AS_BAR0 && info.cpuid == 1 && tx.get_address() >= 0x20 && tx.get_address() < 0x2c &&
           tx.get_data_length() <= 0x2c - tx.get_address())
            as = config_bank1_as;
        return device::receive(tx, info, as);
    }

    virtual ~pcie_test_device() = default;
};

class native_register_target : public pcie_test_support::register_target {
public:
    scc::sc_register_w_storage<std::uint32_t> value;
    scc::sc_register_w_storage<std::uint32_t> readonly;
    scc::sc_register_w_storage<std::uint64_t> wide;
    scc::sc_register_w_storage<std::uint32_t> global;
    unsigned writes = 0;
    std::array<std::uint8_t, 64> memory{};
    int last_cpu = -1;
    bool last_debug = false;
    int nested_cpu = -1, restored_cpu = -1;
    bool nested_debug = false, restored_debug = false, nested_ok = false;
    explicit native_register_target(const sc_core::sc_module_name& nm)
    : pcie_test_support::register_target(nm)
    , value("VALUE", 0x1234, *this)
    , readonly("READONLY", 0x89abcdef, *this)
    , wide("WIDE", 0x1122334455667788ull, *this)
    , global("GLOBAL", 0xabcdef01, *this) {
        add_register(value, 0);
        add_register(readonly, 8, scc::pcie::details::PCIE_AS_DEFAULT, ::pci::PCI_ACCESS_READ);
        add_register(wide, 0x10);
        add_register(global, 0x20, scc::pcie::details::PCIE_AS_GLOBAL);
        install_value_callback();
    }

    void install_nested_callback() {
        readonly.r.set_read_cb([this](const auto& reg, auto& data) {
            nested_cpu = current_cpu();
            nested_debug = in_debug_transaction();
            data = reg.get();
            return true;
        });
        value.r.set_write_cb([this](auto& reg, const auto& data) {
            std::uint32_t readback = 0;
            tlm::tlm_generic_payload nested;
            scc::pcie::details::tx_setup(nested, tlm::TLM_READ_COMMAND, 8, &readback, sizeof(readback));
            scc::pcie::details::tx_set_sbi(nested, scc::pcie::details::sbi_cpuid(9));
            nested_ok = in.get_base_export()->transport_dbg(nested) == sizeof(readback) && nested.is_response_ok();
            restored_cpu = current_cpu();
            restored_debug = in_debug_transaction();
            reg = data;
            return true;
        });
    }

    void install_value_callback() {
        value.r.set_write_cb([this](auto& reg, const std::uint32_t& data) {
            if(!in_reset()) {
                ++writes;
                last_cpu = current_cpu();
                last_debug = in_debug_transaction();
            }
            reg = data;
            return true;
        });
    }
};

class pcie_test : public test_base {
public:
    scc::router<> mmio_router;
    scc::router<> io_router;

    scc::pci::host pcie_root;
    pcie_test_device pcie_device;
    pcie_test_device other_device;
    empty_pcie_device empty_device;
    native_register_target native_target;

    tlm_utils::simple_initiator_socket<pcie_test, scc::LT> mmio;
    tlm_utils::simple_initiator_socket<pcie_test, scc::LT> io;
    tlm_utils::simple_target_socket<pcie_test, scc::LT> msi;

    tlm::tlm_dmi mmio_dmi;
    bool mmio_dmi_valid = false;
    unsigned mmio_invalidations = 0;
    sc_dt::uint64 last_invalidation_start = 0, last_invalidation_end = 0;

    sc_core::sc_vector<::tlm::scc::tlm_signal_bool_in> irq_in{"irq_in", 4};
    std::array<bool, 4> irq_state{};

    static constexpr std::uint64_t DMA_OFFSET = 0x1000;
    std::array<std::uint8_t, 64> dma_memory{};
    bool dma_dmi_enabled = false;
    unsigned dma_transports = 0;
    unsigned dma_dmi_queries = 0;
    int dma_cpuid = -1;

    std::uint64_t msi_addr;
    std::uint32_t msi_data;

    void msi_transport(tlm::tlm_generic_payload& tx, sc_core::sc_time& delay) {
        if(tx.get_address() >= DMA_OFFSET && tx.get_address() - DMA_OFFSET < dma_memory.size()) {
            const auto offset = tx.get_address() - DMA_OFFSET;
            REQUIRE((tx.get_data_length()) <= (dma_memory.size() - offset));
            ++dma_transports;
            dma_cpuid = scc::pcie::details::tx_cpuid(tx);
            if(tx.is_read())
                std::memcpy(tx.get_data_ptr(), dma_memory.data() + offset, tx.get_data_length());
            else
                std::memcpy(dma_memory.data() + offset, tx.get_data_ptr(), tx.get_data_length());
            delay += clock_cycle();
            tx.set_dmi_allowed(dma_dmi_enabled);
            tx.set_response_status(tlm::TLM_OK_RESPONSE);
            return;
        }
        REQUIRE(tx.is_write());
        REQUIRE((tx.get_data_length()) == (sizeof(std::uint32_t)));
        msi_addr = MMAP_PCI_MSI_ADDR + tx.get_address();
        std::memcpy(&msi_data, tx.get_data_ptr(), sizeof(msi_data));
        tx.set_response_status(tlm::TLM_OK_RESPONSE);
    }

    bool dma_get_dmi(tlm::tlm_generic_payload& tx, tlm::tlm_dmi& dmi) {
        ++dma_dmi_queries;
        if(!dma_dmi_enabled || tx.get_address() < DMA_OFFSET || tx.get_address() - DMA_OFFSET >= dma_memory.size())
            return false;
        dmi.set_dmi_ptr(dma_memory.data());
        dmi.set_start_address(DMA_OFFSET);
        dmi.set_end_address(DMA_OFFSET + dma_memory.size() - 1);
        dmi.allow_read_write();
        return true;
    }

    void invalidate_mmio_dmi(sc_dt::uint64 start, sc_dt::uint64 end) {
        ++mmio_invalidations;
        last_invalidation_start = start;
        last_invalidation_end = end;
        if(mmio_dmi_valid && start <= mmio_dmi.get_end_address() && end >= mmio_dmi.get_start_address())
            mmio_dmi_valid = false;
    }

    tlm::tlm_response_status transfer(tlm_utils::simple_initiator_socket<pcie_test, scc::LT>& socket, ::tlm::tlm_command command,
                                      std::uint64_t address, void* data, unsigned size) {
        tlm::tlm_generic_payload tx;
        tx.set_command(command);
        tx.set_address(address);
        tx.set_data_ptr(static_cast<unsigned char*>(data));
        tx.set_data_length(size);
        tx.set_streaming_width(size);
        tx.set_response_status(::tlm::TLM_INCOMPLETE_RESPONSE);
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        socket->b_transport(tx, delay);
        if(delay != sc_core::SC_ZERO_TIME)
            wait(delay);
        return tx.get_response_status();
    }

    template <typename T>
    tlm::tlm_response_status readw(tlm_utils::simple_initiator_socket<pcie_test, scc::LT>& socket, std::uint64_t address, T& data) {
        return transfer(socket, ::tlm::TLM_READ_COMMAND, address, &data, sizeof(T));
    }

    template <typename T>
    tlm::tlm_response_status writew(tlm_utils::simple_initiator_socket<pcie_test, scc::LT>& socket, std::uint64_t address, T data) {
        return transfer(socket, ::tlm::TLM_WRITE_COMMAND, address, &data, sizeof(T));
    }

    std::uint8_t* lookup_mmio_dmi(std::uint64_t address, unsigned size) {
        tlm::tlm_generic_payload tx;
        tx.set_command(::tlm::TLM_READ_COMMAND);
        tx.set_address(address);
        tx.set_data_length(size);
        tx.set_streaming_width(size);
        mmio_dmi_valid = mmio->get_direct_mem_ptr(tx, mmio_dmi);
        if(!mmio_dmi_valid || !mmio_dmi.is_read_write_allowed() || address < mmio_dmi.get_start_address() ||
           address > mmio_dmi.get_end_address() || size - 1 > mmio_dmi.get_end_address() - address)
            return nullptr;
        return mmio_dmi.get_dmi_ptr() + address - mmio_dmi.get_start_address();
    }

    static sc_core::sc_module_name configured_name() {
        auto broker = cci::cci_get_global_broker(cci::cci_originator("pcie_catch2"));
        broker.set_preset_cci_value("pcie.other_device.endian", cci::cci_value("little"));
        broker.set_preset_cci_value("pcie.other_device.TEST_REG.reset_value", cci::cci_value(4321u));
        for(unsigned i = 0; i < 3; ++i)
            broker.set_preset_cci_value("pcie.other_device.CONFIG_ARRAY_" + std::to_string(i) + ".reset_value", cci::cci_value(7u + i));
        broker.set_preset_cci_value("pcie.other_device.pci_cache_line.reset_value", cci::cci_value(std::uint8_t{0x20}));
        return "pcie";
    }

    pcie_test()
    : pcie_test(configured_name()) {}

    explicit pcie_test(const sc_core::sc_module_name& nm)
    : test_base(nm)
    , mmio_router("mmio_router", 4, 2)
    , io_router("io_router", 1, 1)
    , pcie_root("pcie_root", TEST_CONFIG.pcie)
    , pcie_device("pcie_device")
    , other_device("other_device")
    , empty_device("empty_device")
    , native_target("native_target")
    , mmio("mmio")
    , io("io")
    , msi("msi")
    , msi_addr()
    , msi_data() {
        msi.register_b_transport(this, &pcie_test::msi_transport);
        msi.register_get_direct_mem_ptr(this, &pcie_test::dma_get_dmi);
        mmio.register_invalidate_direct_mem_ptr(this, &pcie_test::invalidate_mmio_dmi);
        ::pci::pci_bind(pcie_root, "pci_out", 0, pcie_device, "PCI_IN");
        ::pci::pci_stub(pcie_root, "pci_out", 2);
        ::pci::pci_bind(pcie_root, "pci_out", 15, other_device, "PCI_IN");
        ::pci::pci_bind(pcie_root, "pci_out", 14, empty_device, "PCI_IN");

        mmio.bind(mmio_router.target[0]);
        pcie_root.dma_out.bind(mmio_router.target[1]);
        mmio_router.bind_target(msi, 0, MMAP_PCI_MSI_ADDR, MMAP_PCI_MSI_SIZE);
        mmio_router.bind_target(pcie_root.cfg_in, 1, MMAP_PCI_CFG_ADDR, MMAP_PCI_CFG_SIZE);
        // PCI BARs use absolute bus addresses; MSI writes use offsets at the target.
        mmio_router.bind_target(pcie_root.mmio_in[0], 2, MMAP_PCI_MMIO_ADDR,
                                MMAP_PCI_MSIX_TABLE_ADDR + MMAP_PCI_MSIX_TABLE_SIZE - MMAP_PCI_MMIO_ADDR, false);

        mmio_router.bind_target(native_target.in, 3, 0x30000, 0x1000);

        io.bind(io_router.target[0]);
        io_router.bind_target(pcie_root.io_in[0], 0, MMAP_PCI_IO_ADDR, MMAP_PCI_IO_SIZE, false);

        pcie_root.irq_a.bind(irq_in[0]);
        pcie_root.irq_b.bind(irq_in[1]);
        pcie_root.irq_c.bind(irq_in[2]);
        pcie_root.irq_d.bind(irq_in[3]);
        for(std::size_t i = 0; i < irq_state.size(); ++i) {
            irq_in[i].register_nb_transport(
                [this, i](::tlm::scc::tlm_signal_gp<bool>& tx, ::tlm::tlm_phase& phase, sc_core::sc_time& delay) {
                    CHECK((tx.get_command()) == (tlm::TLM_WRITE_COMMAND));
                    CHECK((phase) == (::tlm::BEGIN_REQ));
                    CHECK((delay) == (sc_core::SC_ZERO_TIME));
                    irq_state[i] = tx.get_value();
                    return ::tlm::TLM_COMPLETED;
                });
        }

        pcie_root.clk.bind(clk);
        pcie_device.clk.bind(clk);
        other_device.clk.bind(clk);
        empty_device.clk.bind(clk);
        native_target.clk.bind(clk);

        bind_reset(pcie_root);
        bind_reset(pcie_device);
        bind_reset(other_device);
        bind_reset(empty_device);
        bind_reset(native_target);
    }

    template <typename T> void pcie_read_cfg(std::uint64_t devno, std::uint64_t offset, T& data) {
        std::uint64_t addr = MMAP_PCI_CFG_ADDR + devno * 4096 + offset;
        {
            INFO("failed to read PCIe config at offset " << std::hex << addr);
            REQUIRE((readw(mmio, addr, data)) == tlm::TLM_OK_RESPONSE);
        }
    }

    template <typename T> void pcie_write_cfg(std::uint64_t devno, std::uint64_t offset, T data) {
        std::uint64_t addr = MMAP_PCI_CFG_ADDR + devno * 4096 + offset;
        {
            INFO("failed to write PCIe config at offset " << std::hex << addr);
            REQUIRE((writew(mmio, addr, data)) == tlm::TLM_OK_RESPONSE);
        }
    }

    std::uint8_t find_cap(std::uint8_t cap_id) {
        std::uint8_t cap, cap_off;
        pcie_read_cfg(0, PCI_CAP_OFFSET, cap_off);
        while(cap_off != 0) {
            pcie_read_cfg(0, cap_off, cap);
            if(cap == cap_id)
                return cap_off;
            pcie_read_cfg(0, cap_off + 1, cap_off);
        }

        return 0;
    }

    void test_unimplemented_bar() {
        std::uint32_t unimplemented_bar;
        pcie_write_cfg(14, PCI_BAR0_OFFSET, ~0u);
        pcie_read_cfg(14, PCI_BAR0_OFFSET, unimplemented_bar);
        {
            INFO("unimplemented bar must be hardwired to 0");
            CHECK((unimplemented_bar) == (0));
        }
    }

    void test_readonly_regs() {
        std::uint8_t old_val;
        std::uint8_t new_val;

        pcie_read_cfg(0, PCI_LATENCY_OFFSET, old_val);
        pcie_write_cfg(0, PCI_LATENCY_OFFSET, (std::uint8_t)~0u);
        pcie_read_cfg(0, PCI_LATENCY_OFFSET, new_val);
        {
            INFO("latency timer register must be read-only");
            CHECK((old_val) == (new_val));
        }

        pcie_read_cfg(0, PCI_HEADER_TYPE, old_val);
        pcie_write_cfg(0, PCI_HEADER_TYPE, (std::uint8_t)~0u);
        pcie_read_cfg(0, PCI_HEADER_TYPE, new_val);
        {
            INFO("header type register must be read-only");
            CHECK((old_val) == (new_val));
        }
    }

    void test_clock_input() {
        const sc_core::sc_time period(10, sc_core::SC_NS);
        CHECK((clk->read()) == (period));
        CHECK((pcie_device.clock_hz()) == (100 * scc::pcie::details::MHz));

        set_clock_period(period * 2);
        wait(clk.value_changed_event());
        wait(sc_core::SC_ZERO_TIME);
        CHECK((pcie_root.clock_cycle()) == (period * 2));
        CHECK((pcie_device.clock_cycle()) == (period * 2));
        CHECK((other_device.clock_hz()) == (50 * scc::pcie::details::MHz));
        CHECK((native_target.clock_cycle()) == (period * 2));

        set_clock_period(sc_core::SC_ZERO_TIME);
        wait(clk.value_changed_event());
        wait(sc_core::SC_ZERO_TIME);
        CHECK((pcie_device.clock_hz()) == (0u));
        bool completed = false;
        auto waiter = sc_core::sc_spawn([&] {
            pcie_device.wait_clock_cycle();
            completed = true;
        });
        wait(period * 2);
        CHECK_FALSE(completed);

        const auto resumed = sc_core::sc_time_stamp();
        set_clock_period(period);
        wait(waiter.terminated_event());
        CHECK(completed);
        CHECK((sc_core::sc_time_stamp() - resumed) == (period));
    }

    void test_legacy_irqs() {
        for(std::size_t i = 0; i < irq_state.size(); ++i) {
            pcie_device.pci_int_pin.v = static_cast<std::uint8_t>(::pci::PCI_IRQ_A + i);
            pcie_device.pci_raise_irq();
            for(std::size_t j = 0; j < irq_state.size(); ++j)
                CHECK((irq_state[j]) == (i == j));
            pcie_device.pci_lower_irq();
            for(bool state : irq_state)
                CHECK_FALSE(state);
        }
    }

    void test_cci_configuration() {
        CHECK((other_device.endian.get_value()) == (scc::pcie::details::ENDIAN_LITTLE));
        CHECK((static_cast<std::uint32_t>(other_device.test_reg.v)) == (4321u));
        CHECK(other_device.initial_test_reg == 4321u);
        CHECK((other_device.config_array[0].v) == (7u));
        CHECK((other_device.config_array[1].v) == (8u));
        CHECK((other_device.config_array[2].v) == (9u));
        auto broker = cci::cci_get_broker();
        auto reset_value = broker.get_param_handle("pcie.other_device.TEST_REG.reset_value");
        REQUIRE(reset_value.is_valid());
        CHECK(reset_value.is_locked());
        CHECK((reset_value.get_cci_value().get<std::uint32_t>()) == (4321u));

        // Native register storage remains independently writable and banked.
        other_device.config_array_bank1[1].v = 99;
        CHECK((other_device.config_array_bank1[1].v) == (99u));
        CHECK((other_device.config_array[1].v) == (8u));
    }

    void test_configuration_target() {
        CHECK((&pcie_device.pci_command) == (&pcie_device.cfg_regs.pci_command));
        auto preset = cci::cci_get_broker().get_param_handle("pcie.other_device.pci_cache_line.reset_value");
        REQUIRE(preset.is_valid());
        CHECK(preset.is_locked());
        CHECK((other_device.pci_cache_line.v) == (0x20u));
        other_device.pci_cache_line.v = 0x40;
        pulse_reset();
        CHECK((other_device.pci_cache_line.v) == (0x20u));

        // One PCI read spans two resources in the target.
        std::uint32_t value = 0;
        pcie_read_cfg(0, 0, value);
        CHECK((value) == (pcie_device.pci_vendor_id.v | (std::uint32_t(pcie_device.pci_device_id.v) << 16)));
        CHECK((writew(mmio, MMAP_PCI_CFG_ADDR, std::uint16_t{1})) == (tlm::TLM_COMMAND_ERROR_RESPONSE));

        // Partial writes retain untouched bytes and invoke the command callback.
        pcie_device.pci_command.v = scc::pci::device::PCI_COMMAND_NO_IRQ;
        pcie_write_cfg(0, 0x4, std::uint8_t{0xff});
        CHECK((pcie_device.pci_command.v) ==
              (scc::pci::device::PCI_COMMAND_NO_IRQ | scc::pci::device::PCI_COMMAND_IO | scc::pci::device::PCI_COMMAND_MMIO |
               scc::pci::device::PCI_COMMAND_BUS_MASTER | scc::pci::device::PCI_COMMAND_PARITY));

        const auto class_code = pcie_device.pci_class.v;
        pcie_device.set_big_endian();
        pcie_read_cfg(0, 0x8, value);
        CHECK((value) == (scc::pcie::details::bswap(class_code)));
        std::uint8_t byte = 0;
        pcie_read_cfg(0, 0x9, byte);
        CHECK((byte) == ((class_code >> 16) & 0xff));
        pcie_device.set_little_endian();

        // Debug access bypasses protection and supports partial writes without side effects.
        pcie_device.pci_command.r.enable_side_effect = false;
        pcie_device.pci_command.v = 0x1234;
        std::uint8_t data = 0xab;
        tlm::tlm_generic_payload debug;
        scc::pcie::details::tx_setup(debug, tlm::TLM_WRITE_COMMAND, MMAP_PCI_CFG_ADDR + 5, &data, 1);
        CHECK((mmio->transport_dbg(debug)) == (1u));
        CHECK((pcie_device.pci_command.v) == (0xab34u));
        pcie_device.pci_command.r.enable_side_effect = true;

        const auto vendor_id = pcie_device.pci_vendor_id.v;
        scc::pcie::details::tx_setup(debug, tlm::TLM_WRITE_COMMAND, MMAP_PCI_CFG_ADDR, &data, 1);
        CHECK((mmio->transport_dbg(debug)) == (1u));
        CHECK((pcie_device.pci_vendor_id.v) == ((vendor_id & 0xff00u) | data));
        pcie_device.cfg_regs.reset();
        CHECK((pcie_device.pci_vendor_id.v) == (vendor_id));

        pcie_device.pci_cache_line.r.set_write_cb([](auto&, const auto&) { return false; });
        CHECK((writew(mmio, MMAP_PCI_CFG_ADDR + 0xc, std::uint8_t{1})) == (tlm::TLM_COMMAND_ERROR_RESPONSE));
        pcie_device.pci_cache_line.r.set_write_cb([](auto& reg, const auto& data) {
            reg = data;
            return true;
        });
    }

    void test_reset() {
        pcie_device.test_reg.v = 55;
        pcie_device.test_reg_io.v = 66;
        other_device.test_reg.v = 1;
        other_device.config_array[0].v = 1;
        pulse_reset();
        CHECK((static_cast<std::uint32_t>(other_device.test_reg.v)) == (4321u));
        CHECK((other_device.config_array[0].v) == (7u));
        CHECK((other_device.config_array_bank1[1].v) == (8u));
        CHECK((static_cast<std::uint32_t>(pcie_device.test_reg.v)) == (1234u));
        CHECK((static_cast<std::uint32_t>(pcie_device.test_reg_io.v)) == (0x1234u));

        write_reset(true);
        auto release_reset = sc_core::sc_spawn([this] {
            wait(clock_cycles(2));
            write_reset(false);
        });
        const auto start = sc_core::sc_time_stamp();
        pcie_device.wait_clock_cycle();
        CHECK((sc_core::sc_time_stamp() - start) == (clock_cycles(3)));
        CHECK(release_reset.terminated());
    }

    void test_vector_slots() {
        std::uint16_t vendor = 0;
        pcie_read_cfg(15, PCI_VENDOR_OFFSET, vendor);
        CHECK((vendor) == (TEST_CONFIG.vendor_id));
        pcie_write_cfg(15, PCI_COMMAND_OFFSET, static_cast<std::uint16_t>(3));
        pcie_write_cfg(15, PCI_BAR2_OFFSET, static_cast<std::uint32_t>(MMAP_PCI_IO_ADDR | ::pci::PCI_BAR_IO));
        std::uint32_t value = 0;
        CHECK((readw(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, value)) == tlm::TLM_OK_RESPONSE);
        CHECK((value) == (0x1234u));
    }

    void test_dma() {
        const std::uint64_t addr = MMAP_PCI_MSI_ADDR + DMA_OFFSET;
        std::uint32_t value = 0x12345678, readback = 0;
        const auto start = sc_core::sc_time_stamp();
        const auto transports = dma_transports;
        const auto queries = dma_dmi_queries;
        REQUIRE(pcie_device.pci_dma_write(addr, sizeof(value), &value));
        CHECK((dma_cpuid) == (0));
        REQUIRE(other_device.pci_dma_read(addr, sizeof(readback), &readback));
        CHECK((dma_cpuid) == (15));
        CHECK((readback) == (value));
        CHECK((sc_core::sc_time_stamp() - start) >= (clock_cycles(2)));
        CHECK((dma_transports - transports) == (2u));

        dma_dmi_enabled = true;
        CHECK((pcie_device.pci_dma_ptr(::pci::PCI_ACCESS_READ_WRITE, addr, sizeof(value))) == (dma_memory.data()));
        CHECK((other_device.pci_dma_ptr(::pci::PCI_ACCESS_READ, addr, sizeof(value))) == (dma_memory.data()));
        CHECK((dma_dmi_queries - queries) == (1u));
        value = 0x87654321;
        REQUIRE(pcie_device.pci_dma_write(addr, sizeof(value), &value));
        REQUIRE(other_device.pci_dma_read(addr, sizeof(readback), &readback));
        CHECK((readback) == (value));
        {
            INFO("cached DMA unexpectedly used b_transport");
            CHECK((dma_transports - transports) == (2u));
        }

        dma_dmi_enabled = false;
        msi->invalidate_direct_mem_ptr(DMA_OFFSET, DMA_OFFSET + dma_memory.size() - 1);
        REQUIRE(other_device.pci_dma_read(addr, sizeof(readback), &readback));
        CHECK((readback) == (value));
        CHECK((dma_cpuid) == (15));
        {
            INFO("DMA used invalidated DMI");
            CHECK((dma_transports - transports) == (3u));
        }
        CHECK((pcie_device.pci_dma_ptr(::pci::PCI_ACCESS_READ_WRITE, addr, sizeof(value))) == (nullptr));
    }

    void test_concurrent_dma_timing() {
        struct quantum_guard {
            sc_core::sc_time previous = tlm::tlm_global_quantum::instance().get();
            ~quantum_guard() { tlm::tlm_global_quantum::instance().set(previous); }
        } guard;
        tlm::tlm_global_quantum::instance().set(clock_cycles(3));
        dma_dmi_enabled = false;
        msi->invalidate_direct_mem_ptr(DMA_OFFSET, DMA_OFFSET + dma_memory.size() - 1);
        const std::uint32_t pattern = 0x78563412;
        std::memcpy(dma_memory.data(), &pattern, sizeof(pattern));
        const auto address = MMAP_PCI_MSI_ADDR + DMA_OFFSET;
        std::array<bool, 2> ok{{true, true}};
        std::array<sc_core::sc_time, 2> elapsed;
        sc_core::sc_event ready;
        sc_core::sc_join join;
        const auto start = sc_core::sc_time_stamp();
        const auto transports = dma_transports;
        join.add_process(sc_core::sc_spawn([&] {
            for(unsigned i = 0; i < 3; ++i) {
                std::uint32_t data = 0;
                ok[0] &= pcie_device.pci_dma_read(address, sizeof(data), &data) && data == pattern;
                if(i == 0) {
                    ready.notify(sc_core::SC_ZERO_TIME);
                    wait(sc_core::sc_time(1, sc_core::SC_NS));
                }
            }
            elapsed[0] = sc_core::sc_time_stamp() - start;
        }));
        join.add_process(sc_core::sc_spawn([&] {
            wait(ready);
            for(unsigned i = 0; i < 3; ++i) {
                std::uint32_t data = 0;
                ok[1] &= other_device.pci_dma_read(address, sizeof(data), &data) && data == pattern;
            }
            elapsed[1] = sc_core::sc_time_stamp() - start;
        }));
        join.wait();
        CHECK(ok[0]);
        CHECK(ok[1]);
        CHECK(dma_transports - transports == 6);
        CHECK(elapsed[0] == clock_cycles(3) + sc_core::sc_time(1, sc_core::SC_NS));
        CHECK(elapsed[1] == clock_cycles(3));
    }

    void test_nested_debug_context() {
        native_target.install_nested_callback();
        std::uint32_t value = 0x76543210;
        tlm::tlm_generic_payload tx;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x30000, &value, sizeof(value));
        scc::pcie::details::tx_set_sbi(tx, scc::pcie::details::sbi_cpuid(7));
        const auto before = sc_core::sc_time_stamp();
        REQUIRE(mmio->transport_dbg(tx) == sizeof(value));
        CHECK(native_target.nested_ok);
        CHECK(native_target.nested_cpu == 9);
        CHECK(native_target.nested_debug);
        CHECK(native_target.restored_cpu == 7);
        CHECK(native_target.restored_debug);
        CHECK(sc_core::sc_time_stamp() == before);
        REQUIRE(writew(mmio, 0x30000, value) == tlm::TLM_OK_RESPONSE);
        CHECK(native_target.nested_ok);
        CHECK(native_target.restored_cpu == 0);
        CHECK_FALSE(native_target.restored_debug);
        native_target.install_value_callback();
    }

    void test_host_transport_boundaries() {
        tlm::tlm_generic_payload tx;
        std::uint32_t value = 0;
        sc_core::sc_time delay = sc_core::SC_ZERO_TIME;
        scc::pcie::details::tx_setup(tx, tlm::TLM_READ_COMMAND, 0, &value, 0);
        pcie_root.cfg_in.get_base_export()->b_transport(tx, delay);
        CHECK(tx.get_response_status() == tlm::TLM_COMMAND_ERROR_RESPONSE);

        // The host must wait for both a running clock and reset deassertion.
        const auto period = clock_cycle();
        set_clock_period(sc_core::SC_ZERO_TIME);
        wait(clk.value_changed_event());
        wait(sc_core::SC_ZERO_TIME);
        bool completed = false;
        auto worker = sc_core::sc_spawn([&] {
            scc::pcie::details::tx_setup(tx, tlm::TLM_READ_COMMAND, 0, &value, sizeof(value));
            pcie_root.cfg_in.get_base_export()->b_transport(tx, delay);
            completed = true;
        });
        wait(sc_core::sc_time(1, sc_core::SC_NS));
        CHECK_FALSE(completed);
        write_reset(true);
        set_clock_period(period);
        wait(clk.value_changed_event());
        wait(sc_core::sc_time(1, sc_core::SC_NS));
        CHECK_FALSE(completed);
        write_reset(false);
        wait(worker.terminated_event());
        CHECK(completed);
        CHECK(tx.is_response_ok());

        pcie_write_cfg(0, PCI_COMMAND_OFFSET, std::uint16_t{2});
        pcie_write_cfg(0, PCI_BAR5_OFFSET, std::uint32_t{0});
        pcie_write_cfg(0, PCI_BAR4_OFFSET, std::uint32_t{MMAP_PCI_MMIO_ADDR});
        REQUIRE(lookup_mmio_dmi(MMAP_PCI_MMIO_ADDR, 4) == pcie_device.bar4);
        pcie_device.bar4_in->invalidate_direct_mem_ptr(0x40, 0x4f);
        CHECK(last_invalidation_start == MMAP_PCI_MMIO_ADDR + 0x40);
        CHECK(last_invalidation_end == MMAP_PCI_MMIO_ADDR + 0x4f);

        // A timed register callback is consumed exactly once at the PCI boundary.
        pcie_write_cfg(0, PCI_COMMAND_OFFSET, std::uint16_t{3});
        pcie_write_cfg(0, PCI_BAR2_OFFSET, std::uint32_t{MMAP_PCI_IO_ADDR | ::pci::PCI_BAR_IO});
        pcie_device.test_reg_io.r.set_write_cb([](auto& reg, const auto& data, sc_core::sc_time& delay) {
            reg = data;
            delay += sc_core::sc_time(3, sc_core::SC_NS);
            return true;
        });
        const auto before = sc_core::sc_time_stamp();
        CHECK(writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, std::uint32_t{0x4321}) == tlm::TLM_OK_RESPONSE);
        CHECK(sc_core::sc_time_stamp() - before == sc_core::sc_time(3, sc_core::SC_NS));
        CHECK(pcie_device.test_reg_io.v == 0x4321);
        pcie_device.test_reg_io.r.set_write_cb([this](auto&, const auto& data) {
            pcie_device.write_test_reg_io(data);
            return true;
        });
    }

    void test_native_register_access() {
        native_target.read_latency = 0;
        native_target.write_latency = 0;
        native_target.set_little_endian();
        native_target.value.v = 0x11223344;
        std::uint8_t byte = 0;
        REQUIRE(readw(mmio, 0x30001, byte) == tlm::TLM_OK_RESPONSE);
        CHECK(byte == 0x33);
        REQUIRE(writew(mmio, 0x30002, std::uint8_t{0xaa}) == tlm::TLM_OK_RESPONSE);
        CHECK(native_target.value.v == 0x11aa3344);

        native_target.set_big_endian();
        REQUIRE(readw(mmio, 0x30001, byte) == tlm::TLM_OK_RESPONSE);
        CHECK(byte == 0xaa);
        REQUIRE(writew(mmio, 0x30000, std::uint8_t{0x5c}) == tlm::TLM_OK_RESPONSE);
        CHECK(native_target.value.v == 0x5caa3344);
        REQUIRE(readw(mmio, 0x30011, byte) == tlm::TLM_OK_RESPONSE);
        CHECK(byte == 0x22);
        REQUIRE(writew(mmio, 0x30016, std::uint8_t{0x99}) == tlm::TLM_OK_RESPONSE);
        CHECK(native_target.wide.v == 0x1122334455669988ull);
        native_target.set_little_endian();

        tlm::tlm_generic_payload tx;
        byte = 0xee;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x30001, &byte, 1);
        const auto before = sc_core::sc_time_stamp();
        auto writes = native_target.writes;
        REQUIRE(mmio->transport_dbg(tx) == 1);
        CHECK(tx.is_response_ok());
        CHECK(native_target.value.v == 0x5caaee44);
        CHECK(native_target.writes == writes + 1);
        CHECK(native_target.last_debug);

        native_target.value.r.enable_side_effect = false;
        byte = 0xdd;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x30002, &byte, 1);
        writes = native_target.writes;
        REQUIRE(mmio->transport_dbg(tx) == 1);
        CHECK(native_target.value.v == 0x5cddee44);
        CHECK(native_target.writes == writes);
        byte = 0;
        scc::pcie::details::tx_setup(tx, tlm::TLM_READ_COMMAND, 0x30002, &byte, 1);
        REQUIRE(mmio->transport_dbg(tx) == 1);
        CHECK(byte == 0xdd);
        CHECK(sc_core::sc_time_stamp() == before);
        native_target.value.r.enable_side_effect = true;

        // Normal accesses enforce the mapping's protection; debug bypasses it.
        REQUIRE(writew(mmio, 0x30008, std::uint32_t{0}) == tlm::TLM_COMMAND_ERROR_RESPONSE);
        CHECK(native_target.readonly.v == 0x89abcdef);
        std::uint32_t value = 0x76543210;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x30008, &value, sizeof(value));
        REQUIRE(mmio->transport_dbg(tx) == sizeof(value));
        CHECK(native_target.readonly.v == value);
        REQUIRE(readw(mmio, 0x30020, value) == tlm::TLM_OK_RESPONSE);
        CHECK(value == 0xabcdef01); // default-space miss falls back to global

        // A failed native callback reports an error without committing storage.
        native_target.value.r.set_write_cb([](auto&, const auto&) { return false; });
        REQUIRE(writew(mmio, 0x30000, std::uint32_t{0}) == tlm::TLM_COMMAND_ERROR_RESPONSE);
        CHECK(native_target.value.v == 0x5cddee44);
        native_target.install_value_callback();

        // Model-specific banks use separate native registers and address maps.
        pcie_device.set_little_endian();
        value = 99;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x24, &value, sizeof(value));
        REQUIRE(pcie_device.receive(tx, scc::pcie::details::sbi_cpuid(1), ::pci::PCI_AS_BAR0) == sizeof(value));
        CHECK(pcie_device.config_array_bank1[1].v == 99);
        CHECK(pcie_device.config_array[1].v == 20);
        value = 0xaabbccdd;
        scc::pcie::details::tx_setup(tx, tlm::TLM_WRITE_COMMAND, 0x23, &value, sizeof(value));
        REQUIRE(pcie_device.receive(tx, scc::pcie::details::SBI_NONE, ::pci::PCI_AS_BAR0) == sizeof(value));
        CHECK(pcie_device.config_array[0].v == 0xdd00000a);
        CHECK(pcie_device.config_array[1].v == 0x00aabbcc);
        CHECK(pcie_device.config_array_bank1[1].v == 99);

        writes = native_target.writes;
        pulse_reset();
        CHECK(native_target.writes == writes);
        CHECK(native_target.value.v == 0x1234);
        CHECK(native_target.readonly.v == 0x89abcdef);
        CHECK(native_target.wide.v == 0x1122334455667788ull);
        CHECK(pcie_device.config_array[0].v == 10);
        CHECK(pcie_device.config_array_bank1[1].v == 20);
    }

    void test_native_target() {
        native_target.read_latency = 1;
        native_target.write_latency = 2;
        std::uint32_t value = 0x98765432, readback = 0;
        auto before = sc_core::sc_time_stamp();
        REQUIRE((writew(mmio, 0x30000, value)) == tlm::TLM_OK_RESPONSE);
        CHECK((sc_core::sc_time_stamp() - before) == (clock_cycles(2)));
        CHECK_FALSE(native_target.last_debug);
        before = sc_core::sc_time_stamp();
        REQUIRE((readw(mmio, 0x30000, readback)) == tlm::TLM_OK_RESPONSE);
        CHECK((sc_core::sc_time_stamp() - before) == (clock_cycle()));
        CHECK((readback) == (value));

        tlm::tlm_generic_payload debug;
        scc::pcie::details::tx_setup(debug, tlm::TLM_WRITE_COMMAND, 0x30000, &value, sizeof(value));
        scc::pcie::details::tx_set_sbi(debug, scc::pcie::details::sbi_cpuid(7));
        before = sc_core::sc_time_stamp();
        CHECK((mmio->transport_dbg(debug)) == (sizeof(value)));
        CHECK((sc_core::sc_time_stamp()) == (before));
        CHECK((native_target.last_cpu) == (7));
        CHECK(native_target.last_debug);

        native_target.map_dmi(native_target.memory.data(), 0x100, 0x13f, ::pci::PCI_ACCESS_READ_WRITE);
        tlm::tlm_generic_payload query;
        scc::pcie::details::tx_setup(query, tlm::TLM_READ_COMMAND, 0x30100, nullptr, 4);
        tlm::tlm_dmi dmi;
        REQUIRE(mmio->get_direct_mem_ptr(query, dmi));
        CHECK((dmi.get_dmi_ptr()) == (native_target.memory.data()));
        CHECK((dmi.get_start_address()) == (0x30100u));
        CHECK((dmi.get_read_latency()) == (clock_cycle()));
        CHECK((dmi.get_write_latency()) == (clock_cycles(2)));
        const sc_core::sc_time original_period = clock_cycle();
        auto clock_invalidations = mmio_invalidations;
        set_clock_period(original_period * 2);
        wait(clk.value_changed_event());
        wait(sc_core::SC_ZERO_TIME);
        CHECK((mmio_invalidations) > (clock_invalidations));
        query.set_address(0x30100);
        REQUIRE(mmio->get_direct_mem_ptr(query, dmi));
        CHECK((dmi.get_read_latency()) == (original_period * 2));
        CHECK((dmi.get_write_latency()) == (original_period * 4));
        set_clock_period(original_period);
        wait(clk.value_changed_event());
        wait(sc_core::SC_ZERO_TIME);

        auto invalidations = mmio_invalidations;
        native_target.remap_dmi(clock_cycles(2), clock_cycles(3));
        CHECK((mmio_invalidations) > (invalidations));
        query.set_address(0x30100);
        REQUIRE(mmio->get_direct_mem_ptr(query, dmi));
        CHECK((dmi.get_read_latency()) == (clock_cycles(2)));
        CHECK((dmi.get_write_latency()) == (clock_cycles(3)));
        invalidations = mmio_invalidations;
        native_target.unmap_dmi(0x100, 0x13f);
        CHECK((mmio_invalidations) > (invalidations));
        query.set_address(0x30100);
        CHECK_FALSE(mmio->get_direct_mem_ptr(query, dmi));
        pulse_reset();
        CHECK((native_target.value.v) == (0x1234u));
    }

    void test_general() {
        std::uint16_t vendor_id = 0, device_id = 0;
        pcie_read_cfg(0, PCI_VENDOR_OFFSET, vendor_id);
        pcie_read_cfg(0, PCI_DEVICE_OFFSET, device_id);
        {
            INFO("no vendor at slot 0");
            REQUIRE((vendor_id) == (TEST_CONFIG.vendor_id));
        }
        {
            INFO("no device at slot 0");
            REQUIRE((device_id) == (TEST_CONFIG.device_id));
        }
        {
            INFO("cannot find PM cap");
            REQUIRE(find_cap(::pci::PCI_CAPABILITY_PM));
        }
        {
            INFO("cannot find MSI cap");
            REQUIRE(find_cap(::pci::PCI_CAPABILITY_MSI));
        }
        {
            INFO("cannot find MSIX cap");
            REQUIRE(find_cap(::pci::PCI_CAPABILITY_MSIX));
        }

        std::uint32_t nodev = 0;
        pcie_read_cfg(1, PCI_VENDOR_OFFSET, nodev);
        {
            INFO("vendor/device reported at slot 1");
            CHECK((nodev) == (0xffffffff));
        }
        pcie_read_cfg(2, PCI_VENDOR_OFFSET, nodev);
        {
            INFO("vendor/device reported at stubbed slot 2");
            CHECK((nodev) == (0xffffffff));
        }

        //
        // test mapping bar0
        //
        pcie_device.pci_declare_bar(0, MMAP_PCI_MMIO_SIZE, ::pci::PCI_BAR_MMIO | ::pci::PCI_BAR_64);
        std::uint32_t dummy = 0; // make sure, nothing has been mapped yet
        {
            INFO("something has already been mapped to PCI MMIO address range");
            CHECK((readw(mmio, MMAP_PCI_MMIO_ADDR, dummy)) == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }
        {
            INFO("something has already been mapped to PCI IO address range");
            CHECK((readw(io, MMAP_PCI_IO_ADDR, dummy)) == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }

        std::uint16_t command = 3; // setup device for MMIO + IO
        pcie_write_cfg(0, PCI_COMMAND_OFFSET, command);

        std::uint32_t bar = 0xffffffff;
        pcie_write_cfg(0, PCI_BAR0_OFFSET, bar);
        pcie_read_cfg(0, PCI_BAR0_OFFSET, bar);

        // should be 4k size | PCI_BAR_MMIO | PCI_BAR_64
        {
            INFO("invalid BAR0 initialization value");
            CHECK((bar) == (0xfffff004));
        }

        // setup bar0
        std::uint64_t bar0 = MMAP_PCI_MMIO_ADDR | (std::uint64_t)::pci::PCI_BAR_64 | (std::uint64_t)::pci::PCI_BAR_MMIO;
        pcie_write_cfg(0, PCI_BAR1_OFFSET, (std::uint32_t)(bar0 >> 32));
        pcie_write_cfg(0, PCI_BAR0_OFFSET, (std::uint32_t)bar0);

        std::uint32_t val = 0; // read bar0 offset 0 (TEST_REG)
        {
            INFO("BAR0 setup failed: cannot read BAR0 range");
            CHECK((readw(mmio, MMAP_PCI_MMIO_ADDR + TEST_REG_OFFSET, val)) == tlm::TLM_OK_RESPONSE);
        }
        {
            INFO("read wrong value from BAR0 area");
            CHECK((val) == (1234));
        }

        //
        // test MSI interrupt
        //
        std::uint32_t bar2 = MMAP_PCI_IO_ADDR | (std::uint64_t)::pci::PCI_BAR_IO;
        pcie_write_cfg(0, PCI_BAR2_OFFSET, bar2);

        std::uint8_t cap_off = find_cap(::pci::PCI_CAPABILITY_MSI);
        {
            INFO("MSI capability not found");
            REQUIRE((cap_off) != (0));
        }

        pcie_write_cfg(0, cap_off + PCI_MSI_ADDR_OFF, (std::uint32_t)MMAP_PCI_MSI_ADDR);
        pcie_write_cfg(0, cap_off + PCI_MSI_DATA_OFF, (std::uint16_t)0xa00);
        std::uint16_t msi_control;
        pcie_read_cfg(0, cap_off + PCI_MSI_CTRL_OFF, msi_control);
        {
            INFO("failed to read MSI control register");
            CHECK((msi_control) == (::pci::PCI_MSI_VECTOR | ::pci::PCI_MSI_QMASK32));
        }
        msi_control |= ::pci::PCI_MSI_ENABLE | ::pci::PCI_MSI_QMASK32 << 3;
        pcie_write_cfg(0, cap_off + PCI_MSI_CTRL_OFF, msi_control);
        msi_data = msi_addr = 0;

        // write bar2 offset 4 (TEST_REG_IO) to trigger MSI interrupt
        {
            INFO("BAR2 setup failed: cannot read BAR2 range");
            CHECK((writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, 0x1234)) == tlm::TLM_OK_RESPONSE);
        }
        wait_clock_cycle();
        {
            INFO("MSI did not arrive");
            CHECK((msi_data) == (0xa00 | TEST_IRQ_VECTOR));
        }
        {
            INFO("MSI did not arrive");
            CHECK((msi_addr) == (MMAP_PCI_MSI_ADDR));
        }

        {
            INFO("BAR2 setup failed: cannot read BAR2 range");
            CHECK((writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, 0)) == tlm::TLM_OK_RESPONSE);
        }

        //
        // test MSI masking
        //
        msi_data = msi_addr = 0;
        pcie_write_cfg(0, cap_off + PCI_MSI_MASK_OFF, 0xffffffff);

        // write bar2 offset 4 (TEST_REG_IO) to trigger MSI interrupt
        {
            INFO("BAR0 setup failed: cannot read BAR2 range");
            CHECK((writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, 0x1234)) == tlm::TLM_OK_RESPONSE);
        }
        wait_clock_cycle();
        {
            INFO("MSI arrived despite masked");
            CHECK((msi_data) == (0));
        }
        {
            INFO("MSI arrived despite masked");
            CHECK((msi_addr) == (0));
        }

        std::uint16_t msi_pending = 0;
        pcie_read_cfg(0, cap_off + PCI_MSI_PEND_OFF, msi_pending);
        {
            INFO("MSI pending bit not set");
            CHECK((msi_pending) == (1u << TEST_IRQ_VECTOR));
        }

        {
            INFO("BAR0 setup failed: cannot read BAR2 range");
            CHECK((writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, 0)) == tlm::TLM_OK_RESPONSE);
        }

        msi_control &= ~::pci::PCI_MSI_ENABLE;
        pcie_write_cfg(0, cap_off + PCI_MSI_CTRL_OFF, msi_control);

        //
        // test MSI-X interrupt
        //
        std::uint8_t msix_off = find_cap(::pci::PCI_CAPABILITY_MSIX);
        {
            INFO("could not find MSIX capability");
            REQUIRE(msix_off);
        }
        std::uint16_t msix_ctrl;
        pcie_read_cfg(0, msix_off + PCI_MSIX_CTRL_OFF, msix_ctrl);
        CHECK((msix_ctrl) == (TEST_MSIX_NVEC - 1));

        std::uint32_t table_bir, table_offset, table, pba;
        pcie_read_cfg(0, msix_off + PCI_MSIX_BIR_OFF, table);
        table_offset = table & ~0x7u;
        table_bir = table & 0x7u;
        {
            INFO("incorrect table offset");
            CHECK((table_offset) == (TEST_MSIX_TBL_OFFSET));
        }
        {
            INFO("MSIX BIR not pointing to BAR3");
            CHECK((table_bir) == (3));
        }
        pcie_read_cfg(0, msix_off + PCI_MSIX_PBA_OFF, pba);
        std::uint32_t pba_expect = (table_offset + TEST_MSIX_NVEC * 16) | 3;
        {
            INFO("MSIX PBA not pointing to BAR3");
            CHECK((pba) == (pba_expect));
        }
        msix_ctrl |= ::pci::PCI_MSIX_ENABLE;
        pcie_write_cfg(0, msix_off + PCI_MSIX_CTRL_OFF, msix_ctrl);

        std::uint64_t bar3 = MMAP_PCI_MSIX_TABLE_ADDR | (std::uint64_t)::pci::PCI_BAR_MMIO;
        pcie_write_cfg(0, PCI_BAR3_OFFSET, (std::uint32_t)bar3);

        msi_addr = msi_data = 0;
        std::uint64_t msix_table_addr = table_offset + MMAP_PCI_MSIX_TABLE_ADDR + TEST_IRQ_VECTOR * 16;
        std::uint32_t msix_addr, msix_data, msix_mask, msix_table_entry;
        {
            INFO("cannot read MSIX vector table");
            CHECK((readw(mmio, msix_table_addr + 0, msix_addr)) == tlm::TLM_OK_RESPONSE);
        }
        {
            INFO("cannot read MSIX vector table");
            CHECK((readw(mmio, msix_table_addr + 8, msix_data)) == tlm::TLM_OK_RESPONSE);
        }
        {
            INFO("cannot read MSIX vector table");
            CHECK((readw(mmio, msix_table_addr + 12, msix_mask)) == tlm::TLM_OK_RESPONSE);
        }
        {
            INFO("MSIX vector table addr entry corrupted");
            CHECK((msix_addr & 3) == (0));
        }
        {
            INFO("MSIX vector table data entry corrupted");
            CHECK((msix_data) == (0));
        }
        {
            INFO("MSIX vector table mask entry corrupted");
            CHECK((msix_mask) == (::pci::PCI_MSIX_MASKED));
        }
        msix_addr = MMAP_PCI_MSI_ADDR + 0x44;
        msix_data = 1234567;
        {
            INFO("cannot write MSIX vector table");
            CHECK((writew(mmio, msix_table_addr + 0, msix_addr + 3)) == tlm::TLM_OK_RESPONSE);
        }
        readw(mmio, msix_table_addr + 0, msix_table_entry);
        {
            INFO("wrong value in MSIX vector table");
            CHECK((msix_table_entry) == (msix_addr));
        }
        {
            INFO("cannot write MSIX vector table");
            CHECK((writew(mmio, msix_table_addr + 8, msix_data)) == tlm::TLM_OK_RESPONSE);
        }
        readw(mmio, msix_table_addr + 8, msix_table_entry);
        {
            INFO("wrong value in MSIX vector table");
            CHECK((msix_table_entry) == (msix_data));
        }
        {
            INFO("BAR2 setup failed: cannot read BAR2 range");
            CHECK((writew(io, MMAP_PCI_IO_ADDR + TEST_REG_IO_OFF, 0x1234)) == tlm::TLM_OK_RESPONSE);
        }
        wait_clock_cycle();
        {
            INFO("got MSIX address despite masked");
            CHECK((msi_addr) == (0));
        }
        {
            INFO("got MSIX data despite masked");
            CHECK((msi_data) == (0));
        }

        std::uint32_t pba_offset = pba & ~0x7u;
        std::uint64_t pba_addr = MMAP_PCI_MSIX_TABLE_ADDR + pba_offset;
        std::uint32_t pba_data = ~0u;
        CHECK((readw(mmio, pba_addr, pba_data)) == tlm::TLM_OK_RESPONSE);
        // interrupt masked, pending bit should be 1
        CHECK((pba_data) == (1 << TEST_IRQ_VECTOR));

        msix_mask = ~::pci::PCI_MSIX_MASKED; // trigger MSI by unmasking
        {
            INFO("cannot write MSIX vector table");
            CHECK((writew(mmio, msix_table_addr + 12, msix_mask)) == tlm::TLM_OK_RESPONSE);
        }
        wait_clock_cycle();
        {
            INFO("got wrong MSIX address");
            CHECK((msi_addr) == (msix_addr));
        }
        {
            INFO("got wrong MSIX data");
            CHECK((msi_data) == (msix_data));
        }

        // interrupt unmasked, pending bit should be 0
        CHECK((readw(mmio, pba_addr, pba_data)) == tlm::TLM_OK_RESPONSE);
        CHECK((pba_data) == (0));

        //
        // test resetting bar0 & bar2
        //
        pcie_write_cfg(0, PCI_BAR0_OFFSET, 0xffffffff);
        pcie_write_cfg(0, PCI_BAR2_OFFSET, 0xffffffff);

        // should not be accessible anymore
        dummy = 0;
        {
            INFO("PCI BAR0 area remained active");
            CHECK((readw(mmio, MMAP_PCI_MMIO_ADDR, dummy)) == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }
        {
            INFO("PCI BAR2 area remained active");
            CHECK((readw(io, MMAP_PCI_IO_ADDR, dummy)) == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        }

        //
        // test mapping bar4
        //
        bar = 0xffffffff;
        pcie_write_cfg(0, PCI_BAR4_OFFSET, bar);
        pcie_read_cfg(0, PCI_BAR4_OFFSET, bar);

        // should be 4k size | PCI_BAR_MMIO | PCI_BAR_64 | PCI_BAR_PREFETCH
        {
            INFO("invalid BAR4 initialization value");
            CHECK((bar) == (0xfffff00c));
        }

        // setup bar0
        std::uint64_t bar4 = (std::uint32_t)MMAP_PCI_MMIO_ADDR | ::pci::PCI_BAR_64 | ::pci::PCI_BAR_MMIO | ::pci::PCI_BAR_PREFETCH;
        pcie_write_cfg(0, PCI_BAR5_OFFSET, (std::uint32_t)(bar4 >> 32));
        pcie_write_cfg(0, PCI_BAR4_OFFSET, (std::uint32_t)bar4);

        val = 0x87654321;
        const auto writes_before = pcie_device.bar_writes;
        const auto before_bar_write = sc_core::sc_time_stamp();
        {
            INFO("BAR4 setup failed: cannot write BAR4 range");
            CHECK((writew(mmio, MMAP_PCI_MMIO_ADDR, val)) == tlm::TLM_OK_RESPONSE);
        }
        CHECK(pcie_device.bar_writes == writes_before + 1);
        CHECK(sc_core::sc_time_stamp() - before_bar_write >= sc_core::sc_time(7, sc_core::SC_NS));
        CHECK((pcie_device.bar4[0]) == (0x21));
        CHECK((pcie_device.bar4[1]) == (0x43));
        CHECK((pcie_device.bar4[2]) == (0x65));
        CHECK((pcie_device.bar4[3]) == (0x87));

        const auto reads_before = pcie_device.bar_reads;
        std::uint32_t forwarded = 0;
        CHECK(readw(mmio, MMAP_PCI_MMIO_ADDR, forwarded) == tlm::TLM_OK_RESPONSE);
        CHECK(forwarded == val);
        CHECK(pcie_device.bar_reads == reads_before + 1);
        tlm::tlm_generic_payload bar_debug;
        scc::pcie::details::tx_setup(bar_debug, tlm::TLM_READ_COMMAND, MMAP_PCI_MMIO_ADDR, &forwarded, sizeof(forwarded));
        const auto debug_before = pcie_device.bar_debugs;
        const auto debug_time = sc_core::sc_time_stamp();
        CHECK(mmio->transport_dbg(bar_debug) == sizeof(forwarded));
        CHECK(forwarded == val);
        CHECK(pcie_device.bar_debugs == debug_before + 1);
        CHECK(sc_core::sc_time_stamp() == debug_time);
        pcie_device.bar_error = true;
        CHECK(readw(mmio, MMAP_PCI_MMIO_ADDR, forwarded) == tlm::TLM_ADDRESS_ERROR_RESPONSE);
        pcie_device.bar_error = false;

        auto allow_dmi = cci::cci_get_broker().get_param_handle(std::string(pcie_device.pci_in.name()) + ".allow_dmi");
        REQUIRE(allow_dmi.is_valid());
        CHECK(pcie_device.pci_in.allow_dmi.get_value());
        ::pci::pci_payload query{};
        query.space = ::pci::PCI_AS_BAR4;
        tlm::tlm_dmi pci_dmi;
        allow_dmi.set_cci_value(cci::cci_value(false));
        CHECK_FALSE(pcie_root.pci_out[0]->pci_get_dmi_ptr(query, pci_dmi));
        allow_dmi.set_cci_value(cci::cci_value(true));
        CHECK(pcie_root.pci_out[0]->pci_get_dmi_ptr(query, pci_dmi));

        std::uint8_t* dmi = lookup_mmio_dmi(MMAP_PCI_MMIO_ADDR, MMAP_PCI_MMIO_SIZE);
        CHECK((dmi) == (pcie_device.bar4));
        CHECK(mmio_dmi_valid);

        pcie_device.bar4_in->invalidate_direct_mem_ptr(0, MMAP_PCI_MMIO_SIZE - 1);
        CHECK_FALSE(mmio_dmi_valid);
        CHECK(lookup_mmio_dmi(MMAP_PCI_MMIO_ADDR, MMAP_PCI_MMIO_SIZE) == pcie_device.bar4);
        CHECK(mmio_dmi_valid);

        //
        // test unmapping bar 4
        //
        pcie_write_cfg(0, PCI_BAR5_OFFSET, 0xffffffff);
        pcie_write_cfg(0, PCI_BAR4_OFFSET, 0xffffffff);
        {
            INFO("BAR4 unmapping did not invalidate DMI");
            CHECK_FALSE(mmio_dmi_valid);
        }
        dmi = lookup_mmio_dmi(MMAP_PCI_MMIO_ADDR, MMAP_PCI_MMIO_SIZE);
        CHECK((dmi) == (nullptr));
    }
};

#endif
