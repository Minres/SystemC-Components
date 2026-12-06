// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 MINRES Technologies GmbH

// PCIe simulation harness adapted from VCML test/testing.{h,cpp}.
// Copyright (C) 2022 MachineWare GmbH. Licensed under Apache-2.0.
#ifndef SCC_TEST_PCIE_CATCH2_SIMULATION_H
#define SCC_TEST_PCIE_CATCH2_SIMULATION_H

#include "clock.h"
#include "reset.h"
#include "scc/pcie/details/component.h"
#include <catch2/catch_test_macros.hpp>
#include <exception>
#include <functional>
#include <scc/pcie/device.h>
#include <scc/pcie/host.h>
#include <scc/report.h>
#include <sysc/kernel/sc_module.h>

// Execute each Catch2 case in a persistent SystemC thread. Assertion exceptions
// return to the test runner instead of escaping through the SystemC kernel.
class test_base : public scc::pcie::details::component {
    scc::reset m_reset;
    scc::clock m_clock;
    sc_core::sc_event m_start;
    std::function<void()> m_test;
    std::exception_ptr m_exception;
    bool m_complete = false;

    void run() {
        while(true) {
            if(!m_test)
                wait(m_start);
            try {
                m_reset.pulse();
                m_test();
            } catch(...) {
                m_exception = std::current_exception();
            }
            m_test = nullptr;
            m_complete = true;
            sc_core::sc_pause();
        }
    }

    static void report_handler(const sc_core::sc_report& report, const sc_core::sc_actions& actions) {
        if(actions == sc_core::SC_DO_NOTHING)
            return;
        if(report.get_severity() != sc_core::SC_INFO)
            FAIL_CHECK(report.what());
        sc_core::sc_report_handler::default_handler(report, actions);
    }

protected:
    void set_clock_period(const sc_core::sc_time& period) { m_clock.clk.write(period); }
    void bind_reset(scc::pcie::details::component& target) { m_reset.rst.bind(target.rst); }
    void pulse_reset() { m_reset.pulse(); }
    void write_reset(bool state) { m_reset.write(state); }

public:
    SC_HAS_PROCESS(test_base);
    explicit test_base(const sc_core::sc_module_name& name)
    : component(name)
    , m_reset("reset")
    , m_clock("clock", 100 * scc::pcie::details::MHz) {
        m_reset.rst.bind(rst);
        clk.bind(m_clock.clk);
        SC_THREAD(run);
    }

    void run_case(std::function<void()> test) {
        struct report_guard {
            sc_core::sc_report_handler_proc previous = sc_core::sc_report_handler::get_handler();
            scc::log previous_level = scc::get_logging_level();
            report_guard() {
                // The original regression treats SystemC warnings as failures.
                if(previous_level < scc::log::WARNING)
                    scc::set_logging_level(scc::log::WARNING);
                sc_core::sc_report_handler::set_handler(&test_base::report_handler);
            }
            ~report_guard() {
                sc_core::sc_report_handler::set_handler(previous);
                scc::set_logging_level(previous_level);
            }
        } guard;
        m_test = std::move(test);
        m_exception = nullptr;
        m_complete = false;
        m_start.notify(sc_core::SC_ZERO_TIME);
        sc_core::sc_start();
        if(m_exception)
            std::rethrow_exception(m_exception);
        REQUIRE(m_complete);
        CHECK(sc_core::sc_get_status() == sc_core::SC_PAUSED);
        m_test = nullptr;
    }
};

#endif
