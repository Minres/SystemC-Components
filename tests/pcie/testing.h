// PCIe regression harness adapted from VCML test/testing.{h,cpp}.
// Copyright (C) 2022 MachineWare GmbH. Licensed under ../LICENSE (Apache-2.0).
#ifndef SCC_PCIE_TESTING_H
#define SCC_PCIE_TESTING_H

#include "clock.h"
#include "reset.h"
#include <gtest/gtest.h>
#include <scc/pcie/device.h>
#include <scc/pcie/host.h>
// Use SCC's native logging API.
#include <scc/report.h>

using namespace sc_core;
using namespace scc;

#define ASSERT_OK(call) ASSERT_EQ(call, tlm::TLM_OK_RESPONSE)
#define EXPECT_OK(call) EXPECT_EQ(call, tlm::TLM_OK_RESPONSE)
#define EXPECT_AE(call) EXPECT_EQ(call, tlm::TLM_ADDRESS_ERROR_RESPONSE)

class test_base : public scc::pcie::details::component {
    generic::reset m_reset;
    generic::clock m_clock;
    std::vector<std::function<void()>> m_tests;

    void run() {
        wait(sc_core::SC_ZERO_TIME);
        for(const auto& test : m_tests) {
            m_reset.pulse();
            test();
            wait(sc_core::SC_ZERO_TIME);
        }
        sc_core::sc_stop();
    }

protected:
    void set_clock_period(const sc_core::sc_time& period) { m_clock.clk.write(period); }
    void bind_reset(scc::pcie::details::component& target) { m_reset.rst.bind(target.rst); }
    void pulse_reset() { m_reset.pulse(); }
    void write_reset(bool state) { m_reset.write(state); }

public:
    SC_HAS_PROCESS(test_base);
    explicit test_base(const sc_core::sc_module_name& nm)
    : scc::pcie::details::component(nm)
    , m_reset("reset")
    , m_clock("clock", 100 * scc::pcie::details::MHz) {
        m_reset.rst.bind(rst);
        clk.bind(m_clock.clk);
        SC_THREAD(run);
    }

    template <typename T> void add_test(const std::string& name, void (T::*fn)()) {
        auto* host = dynamic_cast<T*>(this);
        ASSERT_NE(host, nullptr);
        m_tests.emplace_back([host, fn, name] {
            SCOPED_TRACE(name);
            (host->*fn)();
        });
    }
};
#endif
